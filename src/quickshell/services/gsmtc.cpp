#include "gsmtc.hpp"

#include <windows.h>
#include <shobjidl.h>

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Media.h>
#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Storage.Streams.h>

#include <chrono>
#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <thread>

namespace gsmtc {

namespace {

namespace control = winrt::Windows::Media::Control;
using Manager = control::GlobalSystemMediaTransportControlsSessionManager;
using MediaSession = control::GlobalSystemMediaTransportControlsSession;
using Status = control::GlobalSystemMediaTransportControlsSessionPlaybackStatus;
using Repeat = winrt::Windows::Media::MediaPlaybackAutoRepeatMode;

std::wstring text(const winrt::hstring& value) {
    return std::wstring(value.c_str(), value.size());
}

double seconds(winrt::Windows::Foundation::TimeSpan span) {
    return std::chrono::duration<double>(span).count();
}

// The name the Start menu shows for an app id, or a readable piece of the id.
std::wstring appName(const std::wstring& id) {
    winrt::com_ptr<IShellItem> item;
    const std::wstring path = L"shell:AppsFolder\\" + id;
    PWSTR name = nullptr;
    if (SUCCEEDED(SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(item.put())))
        && SUCCEEDED(item->GetDisplayName(SIGDN_NORMALDISPLAY, &name))) {
        const std::wstring result = name;
        CoTaskMemFree(name);
        return result;
    }
    std::wstring result = id.substr(id.find_last_of(L"!\\") + 1);
    if (result.size() > 4 && _wcsicmp(result.c_str() + result.size() - 4, L".exe") == 0)
        result.resize(result.size() - 4);
    return result;
}

std::string readThumbnail(const winrt::Windows::Storage::Streams::IRandomAccessStreamReference& reference) {
    if (!reference)
        return {};
    const auto stream = reference.OpenReadAsync().get();
    const auto size = static_cast<uint32_t>(stream.Size());
    if (size == 0 || size > 8 * 1024 * 1024)
        return {};
    winrt::Windows::Storage::Streams::DataReader reader(stream);
    reader.LoadAsync(size).get();
    std::string bytes(size, '\0');
    reader.ReadBytes(winrt::array_view<uint8_t>(reinterpret_cast<uint8_t*>(bytes.data()),
        reinterpret_cast<uint8_t*>(bytes.data()) + size));
    return bytes;
}

struct Cache {
    std::wstring name;
    std::wstring track;
    std::wstring title;
    std::wstring artist;
    std::wstring album;
    std::string art;
    int reads = 0;
    // The time is read at every poll; the song's words only now and then, or
    // when the app has just said something.
    int polls = 0;
    long long stamp = 0;
    bool playing = false;
};

Session describe(const MediaSession& session, Cache& cache) {
    Session result;
    result.appId = text(session.SourceAppUserModelId());
    if (cache.name.empty())
        cache.name = appName(result.appId);
    result.appName = cache.name;

    const auto playback = session.GetPlaybackInfo();
    result.playing = playback.PlaybackStatus() == Status::Playing;
    result.paused = playback.PlaybackStatus() == Status::Paused;
    const auto controls = playback.Controls();
    result.canPlay = controls.IsPlayEnabled();
    result.canPause = controls.IsPauseEnabled();
    result.canToggle = controls.IsPlayPauseToggleEnabled();
    result.canNext = controls.IsNextEnabled();
    result.canPrevious = controls.IsPreviousEnabled();
    result.canSeek = controls.IsPlaybackPositionEnabled();
    result.shuffleSupported = controls.IsShuffleEnabled();
    result.repeatSupported = controls.IsRepeatEnabled();
    if (const auto shuffle = playback.IsShuffleActive())
        result.shuffle = shuffle.Value();
    if (const auto mode = playback.AutoRepeatMode())
        result.repeat = mode.Value() == Repeat::Track ? 1 : mode.Value() == Repeat::List ? 2 : 0;

    const auto timeline = session.GetTimelineProperties();
    result.length = seconds(timeline.EndTime() - timeline.StartTime());
    // Read together: what the app last said, and how long ago that was now.
    result.readAt = steadySeconds();
    result.time.position = seconds(timeline.Position() - timeline.StartTime());
    result.time.age = seconds(winrt::clock::now() - timeline.LastUpdatedTime());
    result.time.stamp = timeline.LastUpdatedTime().time_since_epoch().count();
    result.time.length = result.length;
    result.time.playing = result.playing;
    if (const auto rate = playback.PlaybackRate())
        result.time.rate = rate.Value();

    const bool regular = cache.polls++ % 4 == 0;
    const bool said = result.time.stamp != cache.stamp || result.playing != cache.playing;
    cache.stamp = result.time.stamp;
    cache.playing = result.playing;
    if (regular || said) {
        if (const auto media = session.TryGetMediaPropertiesAsync().get()) {
            cache.title = text(media.Title());
            cache.artist = text(media.Artist());
            cache.album = text(media.AlbumTitle());
            const std::wstring track = cache.title + L'\n' + cache.artist;
            const bool changed = track != cache.track;
            if (changed) {
                cache.track = track;
                cache.art.clear();
                cache.reads = 0;
            }
            // The picture often trails the title by a moment, so read it a few times.
            if (cache.reads < 3 && (regular || changed)) {
                ++cache.reads;
                try {
                    cache.art = readThumbnail(media.Thumbnail());
                } catch (const winrt::hresult_error&) {
                }
            }
        }
    }
    result.title = cache.title;
    result.artist = cache.artist;
    result.album = cache.album;
    result.art = cache.art;
    return result;
}

struct Command {
    std::wstring appId;
    Action action;
    double value;
};

void perform(const Manager& manager, const Command& command) {
    for (const auto& session : manager.GetSessions()) {
        if (text(session.SourceAppUserModelId()) != command.appId)
            continue;
        switch (command.action) {
        case Action::Play:
            session.TryPlayAsync().get();
            break;
        case Action::Pause:
            session.TryPauseAsync().get();
            break;
        case Action::Toggle:
            session.TryTogglePlayPauseAsync().get();
            break;
        case Action::Stop:
            session.TryStopAsync().get();
            break;
        case Action::Next:
            session.TrySkipNextAsync().get();
            break;
        case Action::Previous:
            session.TrySkipPreviousAsync().get();
            break;
        case Action::Seek: {
            const auto start = session.GetTimelineProperties().StartTime();
            session.TryChangePlaybackPositionAsync(start.count() + static_cast<int64_t>(command.value * 1e7)).get();
            break;
        }
        case Action::Shuffle:
            session.TryChangeShuffleActiveAsync(command.value != 0).get();
            break;
        case Action::Repeat:
            session.TryChangeAutoRepeatModeAsync(command.value == 1 ? Repeat::Track
                    : command.value == 2                            ? Repeat::List
                                                                    : Repeat::None)
                .get();
            break;
        }
        return;
    }
}

} // namespace

struct Watcher::State {
    Listener listener;
    std::mutex mutex;
    std::condition_variable wake;
    std::deque<Command> commands;
    bool stopping = false;
    std::thread thread;

    void run() {
        winrt::init_apartment();
        try {
            const Manager manager = Manager::RequestAsync().get();
            std::map<std::wstring, Cache> caches;
            for (;;) {
                std::deque<Command> pending;
                {
                    std::unique_lock lock(mutex);
                    wake.wait_for(lock, std::chrono::milliseconds(250), [this] { return stopping || !commands.empty(); });
                    if (stopping)
                        break;
                    pending.swap(commands);
                }

                std::vector<Session> sessions;
                try {
                    for (const auto& command : pending)
                        perform(manager, command);
                    const auto current = manager.GetCurrentSession();
                    const std::wstring first = current ? text(current.SourceAppUserModelId()) : std::wstring();
                    for (const auto& session : manager.GetSessions()) {
                        const std::wstring id = text(session.SourceAppUserModelId());
                        try {
                            Session described = describe(session, caches[id]);
                            sessions.insert(id == first ? sessions.begin() : sessions.end(), std::move(described));
                        } catch (const winrt::hresult_error&) {
                            // the app went away while it was being read
                        }
                    }
                } catch (const winrt::hresult_error&) {
                    continue;
                }
                listener(std::move(sessions));
            }
        } catch (const winrt::hresult_error&) {
            listener({});
        }
        winrt::uninit_apartment();
    }
};

Watcher::Watcher(Listener listener)
    : m_state(std::make_unique<State>()) {
    m_state->listener = std::move(listener);
    m_state->thread = std::thread([state = m_state.get()] { state->run(); });
}

Watcher::~Watcher() {
    {
        const std::lock_guard lock(m_state->mutex);
        m_state->stopping = true;
    }
    m_state->wake.notify_all();
    m_state->thread.join();
}

void Watcher::send(std::wstring appId, Action action, double value) {
    {
        const std::lock_guard lock(m_state->mutex);
        m_state->commands.push_back({ std::move(appId), action, value });
    }
    m_state->wake.notify_all();
}

} // namespace gsmtc
