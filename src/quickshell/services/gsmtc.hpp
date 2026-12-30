#pragma once

// Windows' media controls (GlobalSystemMediaTransportControls) behind a plain
// C++ interface, so that WinRT headers and Qt's macros never meet. All WinRT
// work happens on one worker thread.

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "playclock.hpp"

namespace gsmtc {

struct Session {
    std::wstring appId;
    std::wstring appName;
    std::wstring title;
    std::wstring artist;
    std::wstring album;
    std::string art; // encoded image bytes, empty if the app supplies none

    bool playing = false;
    bool paused = false;
    bool canPlay = false;
    bool canPause = false;
    bool canToggle = false;
    bool canNext = false;
    bool canPrevious = false;
    bool canSeek = false;
    bool shuffleSupported = false;
    bool shuffle = false;
    bool repeatSupported = false;
    int repeat = 0; // 0 off, 1 track, 2 list

    double length = 0;

    // The app's last word on where it is, and when this was read.
    Report time;
    double readAt = 0;
};

enum class Action { Play, Pause, Toggle, Stop, Next, Previous, Seek, Shuffle, Repeat };

class Watcher {
public:
    // Called on the worker thread, about four times a second.
    using Listener = std::function<void(std::vector<Session>)>;

    explicit Watcher(Listener listener);
    ~Watcher();

    Watcher(const Watcher&) = delete;
    Watcher& operator=(const Watcher&) = delete;

    void send(std::wstring appId, Action action, double value = 0);

private:
    struct State;
    std::unique_ptr<State> m_state;
};

} // namespace gsmtc
