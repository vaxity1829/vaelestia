#include "audioproviders.hpp"

#include <qelapsedtimer.h>
#include <qthread.h>

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>
#include <vector>

#include <windows.h>
#include <audioclient.h>
#include <ksmedia.h>
#include <mmdeviceapi.h>
#include <mmreg.h>

namespace caelestia::shell::services {

namespace {

constexpr size_t kWindow = 4096; // samples per spectrum, about 85 ms
constexpr double kLowest = 45.0;
constexpr double kHighest = 14000.0;
constexpr double kRange = 42.0;    // decibels between an empty and a full bar
constexpr double kSilence = -62.0; // quieter than this is silence

// In-place radix-2 FFT; the size is a power of two.
void transform(std::vector<std::complex<double>>& data) {
    const size_t size = data.size();
    for (size_t i = 1, j = 0; i < size; ++i) {
        size_t bit = size >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap(data[i], data[j]);
    }
    for (size_t length = 2; length <= size; length <<= 1) {
        const auto step = std::polar(1.0, -2.0 * std::numbers::pi / static_cast<double>(length));
        for (size_t start = 0; start < size; start += length) {
            std::complex<double> turn(1.0);
            for (size_t i = 0; i < length / 2; ++i) {
                const auto low = data[start + i];
                const auto high = data[start + i + length / 2] * turn;
                data[start + i] = low + high;
                data[start + i + length / 2] = low - high;
                turn *= step;
            }
        }
    }
}

// What the default output is playing, as mono samples.
class Loopback {
public:
    Loopback() {
        CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator),
            reinterpret_cast<void**>(&m_devices));
    }

    ~Loopback() {
        close();
        if (m_devices)
            m_devices->Release();
    }

    Loopback(const Loopback&) = delete;
    Loopback& operator=(const Loopback&) = delete;

    [[nodiscard]] double rate() const { return m_rate; }

    // Opens the default output, or reopens it after the user picked another.
    void follow() {
        IMMDevice* device = nullptr;
        if (!m_devices || FAILED(m_devices->GetDefaultAudioEndpoint(eRender, eConsole, &device)))
            return;
        LPWSTR id = nullptr;
        if (SUCCEEDED(device->GetId(&id))) {
            if (!m_capture || m_id != id) {
                close();
                m_id = id;
                open(device);
            }
            CoTaskMemFree(id);
        }
        device->Release();
    }

    // Appends what arrived since the last call to `ring`; false if nothing did.
    bool read(std::vector<double>& ring, size_t& at) {
        bool any = false;
        UINT32 frames = 0;
        while (m_capture && SUCCEEDED(m_capture->GetNextPacketSize(&frames)) && frames) {
            BYTE* data = nullptr;
            DWORD flags = 0;
            if (FAILED(m_capture->GetBuffer(&data, &frames, &flags, nullptr, nullptr)))
                break;
            const bool silent = flags & AUDCLNT_BUFFERFLAGS_SILENT;
            for (UINT32 frame = 0; frame < frames; ++frame) {
                double sample = 0;
                if (!silent) {
                    const auto* values = reinterpret_cast<const float*>(data) + size_t(frame) * m_channels;
                    for (int channel = 0; channel < std::min(m_channels, 2); ++channel)
                        sample += values[channel];
                    sample /= std::min(m_channels, 2);
                }
                ring[at] = sample;
                at = (at + 1) % ring.size();
            }
            m_capture->ReleaseBuffer(frames);
            any = true;
        }
        return any;
    }

private:
    void open(IMMDevice* device) {
        if (FAILED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(&m_client))))
            return;
        WAVEFORMATEX* format = nullptr;
        if (FAILED(m_client->GetMixFormat(&format)))
            return;
        // Shared mode mixes in 32-bit float.
        const bool floating = format->wBitsPerSample == 32
            && (format->wFormatTag == WAVE_FORMAT_IEEE_FLOAT
                || (format->wFormatTag == WAVE_FORMAT_EXTENSIBLE
                    && reinterpret_cast<WAVEFORMATEXTENSIBLE*>(format)->SubFormat == KSDATAFORMAT_SUBTYPE_IEEE_FLOAT));
        m_channels = format->nChannels;
        m_rate = format->nSamplesPerSec;
        constexpr REFERENCE_TIME buffer = 2'000'000; // 200 ms
        if (floating
            && SUCCEEDED(m_client->Initialize(
                AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK, buffer, 0, format, nullptr))
            && SUCCEEDED(
                m_client->GetService(__uuidof(IAudioCaptureClient), reinterpret_cast<void**>(&m_capture))))
            m_client->Start();
        CoTaskMemFree(format);
    }

    void close() {
        if (m_client)
            m_client->Stop();
        if (m_capture)
            m_capture->Release();
        if (m_client)
            m_client->Release();
        m_capture = nullptr;
        m_client = nullptr;
    }

    IMMDeviceEnumerator* m_devices = nullptr;
    IAudioClient* m_client = nullptr;
    IAudioCaptureClient* m_capture = nullptr;
    std::wstring m_id;
    int m_channels = 2;
    double m_rate = 48000;
};

} // namespace

CavaProvider::CavaProvider(QObject* parent)
    : Service(parent) {}

CavaProvider::~CavaProvider() {
    stop();
}

int CavaProvider::bars() const {
    return static_cast<int>(m_values.size());
}

void CavaProvider::setBars(int bars) {
    bars = qMax(bars, 0);
    if (bars == m_values.size())
        return;
    m_values.fill(0.0, bars);
    m_bars = bars;
    emit barsChanged();
    emit valuesChanged();
}

QVector<double> CavaProvider::values() const {
    return m_values;
}

void CavaProvider::receive(const QVector<double>& values) {
    if (values.size() != m_values.size() || values == m_values)
        return;
    m_values = values;
    emit valuesChanged();
}

void CavaProvider::start() {
    if (m_thread.joinable())
        return;
    m_stopping = false;
    m_thread = std::thread([this] { capture(); });
}

void CavaProvider::stop() {
    m_stopping = true;
    if (m_thread.joinable())
        m_thread.join();
    m_values.fill(0.0);
    emit valuesChanged();
}

// Runs on its own thread for as long as something shows the bars.
void CavaProvider::capture() {
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)))
        return;
    {
        Loopback output;
        std::vector<double> ring(kWindow, 0.0);
        std::vector<std::complex<double>> spectrum(kWindow);
        std::vector<double> magnitude(kWindow / 2);
        QVector<double> values;
        std::vector<double> levels;  // decibels per bar
        std::vector<double> heights; // as last drawn
        std::vector<double> falling; // how fast each is dropping
        size_t at = 0;
        double ceiling = -30.0; // decibels that fill a bar; follows the music
        int quiet = 0;
        QElapsedTimer clock;
        clock.start();
        qint64 followed = -1000;
        while (!m_stopping) {
            const double dt = std::clamp(clock.restart() / 1000.0, 0.001, 0.1);
            followed -= static_cast<qint64>(dt * 1000);
            if (followed <= -1000) {
                output.follow();
                followed = 0;
            }
            // Nothing arrives while nothing plays: let the bars fall.
            if (output.read(ring, at))
                quiet = 0;
            else if (++quiet == 8)
                std::fill(ring.begin(), ring.end(), 0.0);

            for (size_t i = 0; i < kWindow; ++i) {
                const double hann = 0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * double(i) / double(kWindow - 1));
                spectrum[i] = ring[(at + i) % kWindow] * hann;
            }
            transform(spectrum);
            for (size_t i = 0; i < magnitude.size(); ++i)
                magnitude[i] = std::abs(spectrum[i]) / (kWindow / 4.0);

            const int count = m_bars;
            values.resize(count);
            levels.resize(count);
            heights.resize(count, 0.0);
            falling.resize(count, 0.0);
            const double width = output.rate() / double(kWindow);
            const auto at_frequency = [&](double frequency) {
                const double bin = std::clamp(frequency / width, 1.0, double(magnitude.size() - 2));
                const auto low = static_cast<size_t>(bin);
                return std::lerp(magnitude[low], magnitude[low + 1], bin - double(low));
            };
            double loudest = kSilence;
            for (int bar = 0; bar < count; ++bar) {
                // Bars are spaced by pitch, not by frequency. A low one can be
                // narrower than a bin, so read between the bins.
                const double from = kLowest * std::pow(kHighest / kLowest, double(bar) / count);
                const double to = kLowest * std::pow(kHighest / kLowest, double(bar + 1) / count);
                double peak = std::max(at_frequency(from), at_frequency(to));
                for (size_t i = static_cast<size_t>(from / width) + 1; i < std::min<size_t>(size_t(to / width), magnitude.size()); ++i)
                    peak = std::max(peak, magnitude[i]);
                // Music carries less energy the higher it goes.
                levels[bar] = 20.0 * std::log10(peak * std::sqrt(std::sqrt(from * to) / 200.0) + 1e-9);
                loudest = std::max(loudest, levels[bar]);
            }
            // Up quickly to a louder passage, slowly down to a softer one.
            ceiling += (loudest - ceiling) * (1.0 - std::exp(-dt / (loudest > ceiling ? 0.05 : 2.5)));
            ceiling = std::max(ceiling, -38.0);

            for (int bar = 0; bar < count; ++bar) {
                const double level = loudest <= kSilence ? 0.0 : std::clamp((levels[bar] - (ceiling - kRange)) / kRange, 0.0, 1.0);
                levels[bar] = std::pow(level, 1.4);
            }
            // Each peak carries its neighbours with it, giving hills, not spikes.
            for (int bar = 1; bar < count; ++bar)
                levels[bar] = std::max(levels[bar], levels[bar - 1] * 0.72);
            for (int bar = count - 2; bar >= 0; --bar)
                levels[bar] = std::max(levels[bar], levels[bar + 1] * 0.72);

            for (int bar = 0; bar < count; ++bar) {
                if (levels[bar] >= heights[bar]) {
                    heights[bar] += (levels[bar] - heights[bar]) * (1.0 - std::exp(-dt / 0.025));
                    falling[bar] = 0;
                } else {
                    falling[bar] += 4.5 * dt; // they drop as if with weight
                    heights[bar] = std::max(levels[bar], heights[bar] - falling[bar] * dt);
                }
                values[bar] = heights[bar] < 0.004 ? 0.0 : heights[bar];
            }

            QMetaObject::invokeMethod(this, [this, values] { receive(values); }, Qt::QueuedConnection);
            QThread::msleep(10); // one tick of Windows' timer: about 64 a second
        }
    }
    CoUninitialize();
}

} // namespace caelestia::shell::services
