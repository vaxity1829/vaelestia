#pragma once

// Where a player is in its song, between its reports.
//
// Windows' media controls do not stream a position. An app says "I am at 8.9 s"
// when something happens (play, pause, a seek, a change of speed) and leaves
// the rest to be counted. So the clock runs from the last thing the app said,
// at the app's speed, and only moves when the app says something new.

#include <algorithm>
#include <chrono>
#include <cmath>

namespace gsmtc {

// Seconds on a clock that never jumps.
inline double steadySeconds() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

struct Report {
    double position = 0; // as the app last put it
    double age = 0;      // how long ago it did, when this was read
    long long stamp = 0; // when it did: tells a new report from the old one again
    double rate = 1;
    double length = 0;
    bool playing = false;
};

class PlayClock {
public:
    // Another song: nothing known about the last one carries over.
    void reset() { *this = PlayClock(); }

    // `now` is steadySeconds() at the moment the report was read.
    void update(const Report& report, double now) {
        // Some apps leave the speed out, or say 0 while paused.
        const double rate = report.rate >= 0.25 && report.rate <= 4 ? report.rate : 1;
        // A stamp that was never set reads as centuries ago.
        const double age = report.age > 0 && report.age < (std::max)(report.length, 3600.0) ? report.age : 0;
        const bool fresh = !m_known || report.stamp != m_stamp || std::abs(report.position - m_reported) > 0.001;
        const double before = m_known ? at(now) : 0;
        const bool running = m_known && m_playing && report.playing;
        m_length = report.length;

        double to = before;
        if (fresh) {
            to = report.position + (report.playing ? age * rate : 0);
            if (std::abs(report.position - std::round(report.position)) > 0.001)
                m_fine = true;
            // An app that only counts whole seconds means "somewhere in this
            // one": keep our own place if it is in there.
            if (!m_fine && m_known)
                to = std::clamp(before, to, to + 1);
        } else if (m_playing == report.playing && m_rate == rate) {
            return;
        }
        // Paused or resumed without a new report: carry on from where we are,
        // not from the old stamp, which would count the pause as played.

        // A report a hair behind us holds the clock still for that long, rather
        // than stepping the words backwards.
        m_floor = fresh && running && to < before && before - to < k_hold ? before : 0;
        m_anchor = to;
        m_anchorTime = now;
        m_rate = rate;
        m_playing = report.playing;
        m_stamp = report.stamp;
        m_reported = report.position;
        m_known = true;
    }

    [[nodiscard]] double at(double now) const {
        double value = m_anchor;
        if (m_playing) {
            value += (std::max)(0.0, now - m_anchorTime) * m_rate;
            if (m_floor > value && m_floor - value < k_hold)
                value = m_floor;
        }
        if (m_length > 0)
            value = (std::min)(value, m_length);
        return (std::max)(0.0, value);
    }

private:
    static constexpr double k_hold = 0.35;

    double m_anchor = 0;
    double m_anchorTime = 0;
    double m_rate = 1;
    double m_length = 0;
    double m_floor = 0;
    double m_reported = 0;
    long long m_stamp = 0;
    bool m_playing = false;
    bool m_known = false;
    bool m_fine = false; // the app reports fractions of a second
};

} // namespace gsmtc
