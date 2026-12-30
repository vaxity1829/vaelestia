#pragma once

// What the desktop widgets and the desktop menu need from Windows. The menu
// takes the place of Windows' own on an empty piece of desktop; an icon under
// the pointer, or Shift, keeps Windows'. See desktop.cpp.

#include <qobject.h>
#include <qpoint.h>
#include <qstring.h>

#include <windows.h>

namespace app {

class Desktop : public QObject {
    Q_OBJECT

public:
    static Desktop* instance();

    // Windows' own desktop menu, where the shell's was asked for.
    Q_INVOKABLE void showWindowsMenu();
    // A program, a file or a link such as ms-settings:display.
    Q_INVOKABLE void open(const QString& target, const QString& arguments = {});
    // Whether a maximised or fullscreen window hides the screen whose top left
    // corner this is: nothing drawn on its desktop can be seen then.
    [[nodiscard]] Q_INVOKABLE bool covered(int x, int y) const;
    // Whether there is a Windows desktop underneath, with a menu of its own.
    [[nodiscard]] Q_INVOKABLE bool hasWindowsDesktop() const;

    // For the mouse hook: the menu was asked for at this point of the screen.
    void request(POINT point);

signals:
    // In the coordinates QML places windows by.
    void menuRequested(qreal x, qreal y);

private:
    Desktop() = default;

    POINT m_point{};
};

// Called by the mouse hook on its own thread (winkey.cpp). True if the event
// was taken for the menu.
bool desktopMouse(WPARAM message, const MSLLHOOKSTRUCT& event);
void setDesktopMenu(bool on);
void stopDesktopMenu();

} // namespace app
