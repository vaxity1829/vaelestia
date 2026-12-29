#pragma once

// Windows' own settings that the shell shows: the input languages, and whether
// the computer is set never to sleep.

#include <qobject.h>
#include <qtimer.h>
#include <qvariant.h>

namespace app {

// The installed keyboard layouts, and the one the app in use types with.
class KeyboardLayouts : public QObject {
    Q_OBJECT
    // [{ code: "EN", label: "EN - English (US)" }]
    Q_PROPERTY(QVariantList layouts READ layouts NOTIFY changed)
    Q_PROPERTY(int activeIndex READ activeIndex NOTIFY changed)

public:
    explicit KeyboardLayouts(QObject* parent = nullptr);

    [[nodiscard]] QVariantList layouts() const { return m_layouts; }
    [[nodiscard]] int activeIndex() const { return m_active; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void switchTo(int index);

signals:
    void changed();

private:
    QVariantList m_layouts;
    QList<quintptr> m_handles;
    int m_active = -1;
    QTimer m_timer;
};

// Whether Windows, on the current power source, never puts itself to sleep.
class SleepSetting : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool never READ never NOTIFY neverChanged)
    // "Keep awake" is on only because of this setting. Kept across restarts.
    Q_PROPERTY(bool mirrored READ mirrored WRITE setMirrored NOTIFY mirroredChanged)

public:
    explicit SleepSetting(QObject* parent = nullptr);

    [[nodiscard]] bool never() const { return m_never; }
    [[nodiscard]] bool mirrored() const { return m_mirrored; }
    void setMirrored(bool mirrored);

signals:
    void neverChanged();
    void mirroredChanged();

private:
    void poll();

    bool m_never = false;
    bool m_mirrored = false;
    QTimer m_timer;
};

// Upstream names the current layout by looking it up in X11's list of them; a
// list of the installed ones stands in (see CAELESTIA_XKB_RULES_PATH).
void writeKeyboardNames();

} // namespace app
