#pragma once

// What the desktop widgets and the desktop menu need from Windows. The menu
// takes the place of Windows' own on an empty piece of desktop; an icon under
// the pointer, or Shift, keeps Windows'. See desktop.cpp.

#include <qfont.h>
#include <qlist.h>
#include <qobject.h>
#include <qpoint.h>
#include <qquickitem.h>
#include <qstring.h>
#include <qvariant.h>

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
    // Where `item` is, for the visualiser drawn by another program (rust/): its
    // window's handle, how solid it is, and its four corners in pixels of the
    // screen. Empty while it is not shown.
    [[nodiscard]] Q_INVOKABLE QList<double> onScreen(QQuickItem* item) const;
    // Text for that program, which draws none itself: laid out as Qt's own text
    // is, each row of it a picture of how much each pixel is covered, `scale`
    // pixels to a unit. `width` 0 keeps it on one row, as wide as it comes.
    // Without `pictures`, only how much room it takes.
    [[nodiscard]] Q_INVOKABLE QVariantMap textRows(
        const QString& text, const QFont& font, qreal width, int align, qreal scale, bool pictures) const;

    // While `main` is the shell's own wallpaper folder, the others looked in
    // with it (wm/wallpaperfolders.hpp); none for a folder that was chosen.
    [[nodiscard]] Q_INVOKABLE QStringList alsoWallpapers(const QString& main) const;

    // Makes a picture Windows' own wallpaper too, for who has asked for that in
    // Settings. `copy` is where one that Windows cannot take is written out
    // first; a video is left alone.
    Q_INVOKABLE void setWindowsWallpaper(const QString& picture, const QString& copy);

    // Lets go of what editing the widgets or a panel left behind: pictures and
    // caches Qt holds in case they are wanted again, and then every page not in
    // use, which Windows keeps at hand for whoever asks first.
    Q_INVOKABLE void giveBackMemory();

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
