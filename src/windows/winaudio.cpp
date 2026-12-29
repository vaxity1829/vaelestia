#include "winaudio.hpp"

#include <qdebug.h>

#include <initguid.h> // makes mmdeviceapi's PKEY definitions real objects
#include <windows.h>
#include <objidl.h>
#include <mmdeviceapi.h>
#include <audiopolicy.h>
#include <endpointvolume.h>
#include <propvarutil.h>
#include <functiondiscoverykeys_devpkey.h>

namespace caelestia::win {

using Qt::StringLiterals::operator""_s;

namespace {

void releaseEndpoint(WinAudio::Endpoint& endpoint) {
    if (endpoint.volume) {
        endpoint.volume->Release();
        endpoint.volume = nullptr;
    }
}

} // namespace

WinAudio::WinAudio(QObject* parent)
    : QObject(parent) {
    const HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
        __uuidof(IMMDeviceEnumerator), reinterpret_cast<void**>(&m_enumerator));
    m_available = SUCCEEDED(hr);
    if (!m_available)
        qWarning() << "[WinAudio] MMDeviceEnumerator unavailable, hr =" << hr;

    connect(&m_pollTimer, &QTimer::timeout, this, &WinAudio::poll);
    m_pollTimer.setInterval(300);
    if (m_available)
        m_pollTimer.start();
    refresh();
}

WinAudio::~WinAudio() {
    releaseEndpoint(m_output);
    releaseEndpoint(m_input);
    if (m_enumerator)
        m_enumerator->Release();
}

bool WinAudio::openEndpoint(bool render, Endpoint& endpoint, QString* name) {
    if (!m_enumerator)
        return false;

    IMMDevice* device = nullptr;
    HRESULT hr = m_enumerator->GetDefaultAudioEndpoint(render ? eRender : eCapture, eMultimedia, &device);
    if (FAILED(hr))
        return false;

    releaseEndpoint(endpoint);
    hr = device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr,
        reinterpret_cast<void**>(&endpoint.volume));
    if (SUCCEEDED(hr) && name) {
        IPropertyStore* store = nullptr;
        if (SUCCEEDED(device->OpenPropertyStore(STGM_READ, &store))) {
            PROPVARIANT var;
            PropVariantInit(&var);
            if (SUCCEEDED(store->GetValue(PKEY_Device_FriendlyName, &var)))
                *name = QString::fromWCharArray(var.pwszVal);
            PropVariantClear(&var);
            store->Release();
        }
    }
    device->Release();
    return SUCCEEDED(hr);
}

void WinAudio::refresh() {
    QString name;
    if (openEndpoint(true, m_output, &name) && name != m_outputName) {
        m_outputName = name;
        emit defaultOutputNameChanged();
    }
    openEndpoint(false, m_input, nullptr);
    poll();
}

void WinAudio::poll() {
    if (m_output.volume) {
        BOOL muted = FALSE;
        float level = 0;
        if (SUCCEEDED(m_output.volume->GetMute(&muted)) && SUCCEEDED(m_output.volume->GetMasterVolumeLevelScalar(&level))) {
            const qreal newLevel = level;
            const bool newMuted = muted != FALSE;
            if (!qFuzzyCompare(m_output.level, newLevel)) {
                m_output.level = newLevel;
                emit outputVolumeChanged();
            }
            if (m_output.muted != newMuted) {
                m_output.muted = newMuted;
                emit outputMutedChanged();
            }
        }
    }
    if (m_input.volume) {
        BOOL muted = FALSE;
        float level = 0;
        if (SUCCEEDED(m_input.volume->GetMute(&muted)) && SUCCEEDED(m_input.volume->GetMasterVolumeLevelScalar(&level))) {
            const qreal newLevel = level;
            const bool newMuted = muted != FALSE;
            if (!qFuzzyCompare(m_input.level, newLevel)) {
                m_input.level = newLevel;
                emit inputVolumeChanged();
            }
            if (m_input.muted != newMuted) {
                m_input.muted = newMuted;
                emit inputMutedChanged();
            }
        }
    }
}

bool WinAudio::available() const {
    return m_available;
}

qreal WinAudio::outputVolume() const {
    return m_output.level < 0 ? 0 : m_output.level;
}

void WinAudio::setOutputVolume(qreal volume) {
    if (!m_output.volume || qFuzzyCompare(m_output.level, volume))
        return;
    m_output.volume->SetMasterVolumeLevelScalar(static_cast<float>(volume), nullptr);
    m_output.level = volume;
    emit outputVolumeChanged();
}

bool WinAudio::outputMuted() const {
    return m_output.muted;
}

void WinAudio::setOutputMuted(bool muted) {
    if (!m_output.volume || m_output.muted == muted)
        return;
    m_output.volume->SetMute(muted, nullptr);
    m_output.muted = muted;
    emit outputMutedChanged();
}

qreal WinAudio::inputVolume() const {
    return m_input.level < 0 ? 0 : m_input.level;
}

void WinAudio::setInputVolume(qreal volume) {
    if (!m_input.volume || qFuzzyCompare(m_input.level, volume))
        return;
    m_input.volume->SetMasterVolumeLevelScalar(static_cast<float>(volume), nullptr);
    m_input.level = volume;
    emit inputVolumeChanged();
}

bool WinAudio::inputMuted() const {
    return m_input.muted;
}

void WinAudio::setInputMuted(bool muted) {
    if (!m_input.volume || m_input.muted == muted)
        return;
    m_input.volume->SetMute(muted, nullptr);
    m_input.muted = muted;
    emit inputMutedChanged();
}

QString WinAudio::defaultOutputName() const {
    return m_outputName;
}

} // namespace caelestia::win
