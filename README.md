<div align="center">

<h1>
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/wordmark-dark.png">
  <img src="docs/images/wordmark-light.png" alt="Vaelestia: Caelestia for Windows 11" width="440">
</picture>
</h1>

**Caelestia for Windows 11: the Caelestia shell ported to Windows, with a lot more built on top.**

[![Release](https://img.shields.io/github/v/release/vaxity1829/vaelestia?style=for-the-badge&color=cbbfe6&labelColor=17171c)](https://github.com/vaxity1829/vaelestia/releases/latest)
![Windows 11](https://img.shields.io/badge/Windows-11-cbbfe6?style=for-the-badge&labelColor=17171c)
[![Licence](https://img.shields.io/badge/Licence-GPL--3.0-cbbfe6?style=for-the-badge&labelColor=17171c)](LICENSE)

<a href="https://github.com/vaxity1829/vaelestia/releases/latest/download/Vaelestia-Setup.exe">
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/download-dark.png">
  <img src="docs/images/download-light.png" alt="Download the installer for Windows 11" width="325">
</picture>
</a>

[What it adds](#more-than-caelestia) · [A look around](#a-look-around) · [Install](#install-it) · [Keys](#keys) · [Workspaces](#workspaces) · [Build it](#build-it-yourself)

<img src="docs/images/tour-12.webp" alt="A tour of Vaelestia: launcher, dashboard and weather, Wi-Fi and Bluetooth, volume, notifications, power menu, mini taskbar, colour schemes and settings" width="100%">

<sub>Recorded with made-up apps, networks and notifications. The pointer, zoom, highlight and labels were added for the tour. Song shown: "golden hour" by JVKE (the lines in its lyrics panel are stand-ins).</sub>

</div>

> [!NOTE]
> **Caelestia Shell was created by [Soramane](https://github.com/soramanew) and the
> [caelestia-dots](https://github.com/caelestia-dots/shell) contributors.** The design and the
> shell itself are theirs. Vaelestia is a modified version by @Vaxity1829, under the same
> GPL-3.0 licence. The upstream QML in `qml\` is unmodified; the Windows parts and everything
> added are in `src\` and `shims\`.

## More than Caelestia

Vaelestia starts as Caelestia Shell and keeps going. Added on top of it:

- **[Desktop widgets](#desktop-widgets):** clock, synced lyrics, what is playing, weather,
  system load, a calendar, an audio visualiser, your own text and a picture, each with its
  own settings, plus undo and editing several at once.
- **Free transform and perspective grids:** lay widgets flat along a wall or floor of your
  wallpaper.
- **A desktop right-click menu** in the shell's own style.
- **A guide** on the first start that shows where everything is and lets you try it.
- **A mini taskbar** along the bottom edge, with icons that grow under the pointer and,
  if you like, a launcher button.
- **A step-by-step installer and updates:** install for yourself or for everyone, and the
  shell looks for newer releases itself.
- **Reset to default** on each page of Settings.

It is not a superset: a few Linux-only parts of Caelestia, such as screen recording, game
mode and the lock screen, are not here. The details are [further down](#the-details).

## Widgets and wallpapers

<img src="docs/images/wallpapers-2.webp" alt="Widgets laid along both sides of the screen with the dashboard open, while the wallpaper picker steps through twelve wallpapers and the colours follow each one" width="100%">

Type `>wallpaper` in the launcher and move through your pictures. The desktop previews each
one, and with dynamic colours the whole shell follows.

<sub>A hand-made widget layout with nothing playing; apps, weather and system figures are made up.
Wallpapers from the elementary OS set: photographs by their named authors on Unsplash and
Pexels, and "odin" by Ryan Gorley and Brendon Porter
(<a href="https://creativecommons.org/licenses/by-sa/4.0/">CC BY-SA 4.0</a>).</sub>

## A look around

<table>
<tr>
<td width="50%"><img src="docs/images/launcher-2.webp" alt="Launcher"><br><b>Launcher</b><br><sub>Tap the Windows key and type.</sub></td>
<td width="50%"><img src="docs/images/schemes-2.webp" alt="Colour schemes"><br><b>Colour schemes</b><br><sub><code>&gt;scheme</code>, or colours taken from your wallpaper.</sub></td>
</tr>
<tr>
<td><img src="docs/images/dashboard-3.webp" alt="Dashboard"><br><b>Dashboard</b><br><sub>Weather, calendar, resources and what is playing.</sub></td>
<td><img src="docs/images/performance-2.webp" alt="Performance"><br><b>Performance</b><br><sub>Processor, graphics, memory, storage, network and battery.</sub></td>
</tr>
<tr>
<td><img src="docs/images/media-3.webp" alt="Media controls"><br><b>Media</b><br><sub>Controls for any player Windows knows about, with lyrics.</sub></td>
<td><img src="docs/images/sidebar-2.webp" alt="Notifications and quick toggles"><br><b>Sidebar</b><br><sub>Windows notifications, Keep awake and quick toggles.</sub></td>
</tr>
<tr>
<td><img src="docs/images/settings-2.webp" alt="Settings"><br><b>Settings</b><br><sub>Everything in one window, in the shell's own style.</sub></td>
<td><img src="docs/images/about-9.webp" alt="About page"><br><b>About</b><br><sub>With the animated logo.</sub></td>
</tr>
<tr>
<td><img src="docs/images/session-2.webp" alt="Power menu"><br><b>Power menu</b><br><sub>Log out, shut down, hibernate, restart.</sub></td>
<td><img src="docs/images/installer-9.webp" alt="Installer"><br><b>Installer</b><br><sub>Just for you or for everyone. A newer one updates it; an older one warns you first.</sub></td>
</tr>
</table>

<div align="center">
<img src="docs/images/taskbar-close-2.webp" alt="Mini taskbar icons growing under the pointer" width="464"><br>
<sub><b>Mini taskbar</b>: push the pointer to the bottom edge.</sub>
</div>

Also in the box: workspaces in the style of Hyprland, an audio visualiser on the desktop, rounded
window corners, Wallpaper Engine support and an option to replace Explorer's taskbar and menus.

## Install it

Run `Vaelestia-Setup.exe` from the [latest release](https://github.com/vaxity1829/vaelestia/releases/latest).
It is a step-by-step installer and needs no Qt or C++ runtime on the PC.

> [!IMPORTANT]
> The files are not signed, so Windows or an antivirus may warn about them. On the blue
> "Windows protected your PC" box, choose **More info** if it is there, then **Run anyway**.
> Only do that for a copy from this repository's releases.

It asks who it is for:

- **Install for me** (default): into `%LOCALAPPDATA%\Programs\Vaelestia`, or a
  folder you choose. No administrator rights.
- **Install for everyone**: into `Program Files\Vaelestia`. Windows asks for
  administrator permission.

It then offers the switches below, plus Start menu and desktop shortcuts and
"Start with Windows". Running a newer one updates the copy that is there and
keeps your choices; an older one says **Downgrade** and warns you before it does
anything. Uninstall from Windows' list of installed apps: that also
turns off "Replace Explorer" and "Start with Windows", and keeps your settings
unless you say otherwise. `vaelestia-shell.exe --setup --preview` shows the
installer's pages without changing anything.

**No installer:** releases also carry `Vaelestia-<version>-portable.zip`. Extract
it somewhere it can stay and run `vaelestia-shell.exe`.

**Updates:** the shell looks once an hour, and on Settings > Updates, for a newer
`Vaelestia-Setup.exe` in this repository's releases.

## The guide

The first start opens a short guide in the shell's own style: the launcher,
dashboard, sidebar, sliders, mini taskbar, workspaces, tiling, widgets,
colours, Settings and the power menu. Every step has a moving picture that shows
the mouse way first (where to push, what to click, which way to drag) and then
the keys. Each one can be skipped, gone back to, tried yourself or shown to you, and the guide
folds into a corner while you try.
Open it again with `>guide` in the launcher, from the desktop's right-click menu,
the tray icon or Settings > About.

<img src="docs/images/guide-2.webp" alt="The first screen of the guide: its steps listed down the left, beside a welcome and the Start button" width="100%">

<sub>Made-up apps and figures. The song's lyric lines are stand-ins.</sub>

## Desktop widgets

Right-click the desktop for the shell's own menu: add a widget, edit widgets,
wallpaper, display settings and so on. There is a clock, synced lyrics, what is
playing, weather, system load, a calendar, an audio visualiser, your own text and
a picture.

<p align="center">
<img src="docs/images/widgets-5.webp" alt="A tour of the desktop widgets: the right-click menu, edit mode, perspective grids, removing several at once and undoing it" width="100%">
<img src="docs/images/widgets-stretch-3.webp" alt="Arranging widgets: smart guides snapping one in line with the same gap, sides dragged to widen a calendar, crop a cover, show more lyrics and restack the system rings, and a perspective grid and the widget on it snapping into place" width="100%">
<img src="docs/images/widgets-grid-4.webp" alt="Edit mode: a clock and a calendar lying on a floor grid, a second grid round four more widgets, and the settings of a grid" width="100%">
</p>

- In edit mode, drag a widget to move it, and drag a corner or turn the wheel
  over it to resize it. Its settings (typeface, size, colours, background and
  what suits that widget) open beside it.
- Drag a **side** to widen or heighten it one way. The type stays its size and
  nothing is pulled out of shape: the padding and the parts take up the room (a
  longer progress bar, more of the cover, bigger calendar days, more lines of
  lyrics, rings that spread out or stack). It works for widgets lying in
  perspective too. Double-click the side for its own width or height again.
- **Smart guides** snap a widget as you drag it: level with another's sides or
  middle, the same gap as between two others, halfway between two, the same
  margin, or the middle of the screen. Resizing matches another's width or
  height, and turning settles at 45° steps or another's slant. They work on
  perspective grids too. Hold Alt to see distances, Shift to place one anywhere.
- **Lock to grid** keeps widgets on a 20, 40 or 80 pixel grid where no smart
  guide holds them. A widget on a perspective grid keeps to that grid's cells,
  and the perspective grids themselves catch on the screen's grid, edges,
  middle and each other as you shape or move them (Shift to not catch).
- **My widgets**, or **Turn widgets on or off** in the desktop's menu, switches
  each one, or all of them, without losing its settings.
- **Ctrl+Z** and **Ctrl+Y** undo and redo, up to 50 steps (also in the edit bar
  and the desktop's menu), so a removed widget comes back.
- Drag a box around several widgets, or Ctrl+click them, to move, resize, lock,
  turn off or remove them together, put them in a grid or flatten them, line
  them up or space them evenly. **My widgets** has ticks for picking them.
- **Free transform** lets each corner go where you drag it, so a widget can lie
  in perspective on the wallpaper. **Flat** undoes it. A widget shaped this way
  is in Free transform again the next time you pick it.
- **Perspective** makes grids you fit to a wall or floor of your wallpaper (as
  many as you like, each with its own cells, colour, thickness and lines or
  dots). Widgets dragged over one lie flat on it and slide along it, corners
  catch on its lines, and it can stay on the desktop. Widgets on a grid move and
  reshape with it (a switch on each grid) and can be turned where they lie; drag
  one off and it is flat again.
- **Grid from this shape** makes a grid out of a widget you have already shaped,
  and **Put my widgets in a perspective**, in the desktop's menu, wraps one round
  all of them without moving them.
- The settings panel is dragged by its title, sized by its edges and folded
  away; the bar can be dragged too. A double click puts either back.
- Desktop icons keep Windows' own right-click menu, and Shift + right-click or
  **More options** gives Windows' menu for the desktop. The switch is in the
  tray menu and in Settings > Windows.

## Keys

| Keys | Opens |
| --- | --- |
| Windows, or Ctrl+Alt+A | Launcher (also: the logo on the bar, or the tray icon) |
| Ctrl+Alt+D | Dashboard |
| Ctrl+Alt+N | Sidebar |
| Ctrl+Alt+U | Utilities |
| Ctrl+Alt+X | Power menu |
| Ctrl+Alt+S | Settings |

Change them in `%LOCALAPPDATA%\Caelestia\Caelestia Shell (Windows)\shortcuts.json`
(tray menu: "Edit hotkeys"). The log is `shell.log` in the same folder. Settings
and data folders keep the Caelestia name, so nothing is lost by the rename.

## Workspaces

The shell has its own workspaces, in the style of Hyprland; Windows' virtual
desktops are not used. Switching slides the windows sideways; the special
workspace comes up from below.

| Keys | Does |
| --- | --- |
| Win+1 to Win+0 | Go to workspace 1 to 10 |
| Win+Shift+1 to Win+Shift+0 | Move the window there |
| Win+Ctrl+Left / Right | Previous or next workspace |
| Win+S, Win+Alt+S | Show the special workspace, or move the window to it |
| Win+Q | Close the window |
| Win+F | Toggle maximised |
| Win+Arrows | Focus a window |
| Win+Shift+Arrows | Swap with that neighbour (tiling off: snap) |
| Win+left-drag, Win+right-drag | Move, or resize, a window |
| Win+Alt+Space | Float a tiled window, or tile it again |
| Win+J | Turn a split: side by side, or stacked |
| Win+= / -, Win+Shift+= / - | Wider or narrower, taller or shorter |

Windows of other workspaces are cloaked, as Windows does with those of its other
virtual desktops: a busy program cannot hold up the switch. Alt+Tab lists them
all, and picking one goes to its workspace. Anything else that calls a window up
brings it to you instead: opening an app that only runs once (Task Manager,
Settings) again, or clicking its tray icon or notification. They come back when
the shell quits, or if it dies. Win+L stays with Windows, and windows of programs
running as administrator may not follow their workspace.

## Tiling

Windows are laid out as Hyprland's "dwindle" layout does, moving with
Caelestia's own animation curves:

- A new window splits the one under the pointer, at once, even while its app is
  still loading; the rest close up behind a window that goes.
- Opening, moving and minimising run side by side: a window can be minimised
  while it is still opening.
- The focus follows the pointer. The window in use has an accent border.
- A window just opened keeps the focus until you click elsewhere or move the
  pointer onto it.
- A window alone has the same gap round it as several do.
- Hold a window by its title bar and the others fill its place. Drop it on a
  window to take that half, or where it was to put everything back.
- Drag an edge between two windows and both resize, live. The screen's own edges
  do not move.
- Each workspace has its own layout on each screen.
- Dialogs, fixed-size windows, full screen games and floated windows are left
  alone. So are programs running as administrator, which Windows does not let
  the shell move.

It is on by default. Settings > Windows, or the tray menu, turns it off and puts
windows back where they were.

## The details
<details>
<summary><b>Taking over from Windows</b></summary>

The menu (right-click the shell's icon in the tray at the bottom of the bar; the
arrow there opens the tray icons as a menu) has Quit, Restart and these switches.

| Menu item | Default | What it does |
| --- | --- | --- |
| Windows key opens the launcher | on | A lone tap no longer opens Start, over fullscreen apps too: the shell comes up with the launcher. Win+E, Win+Tab and the rest stay with Windows. |
| Tile windows like Hyprland | on | See "Tiling". |
| Round window corners like the shell's | on | See "Rounded corners". |
| Hide the Windows taskbar | on | Comes back when the shell quits or crashes. |
| Keep windows from minimising | off | Removes minimise buttons and undoes any minimising. Borderless fullscreen games are left alone. |
| Replace Explorer's taskbar and menus | off | See "Replacing Explorer". |
| Shell menu on the desktop's right click | on | See "Desktop widgets". The menu also has "Edit desktop widgets". |

While a window running as administrator has focus, the Windows key still opens
Start.

</details>

<details>
<summary><b>Replacing Explorer</b></summary>

Vaelestia becomes your Windows shell from the next sign-in (your account only).
Explorer keeps running underneath, so Settings, the Store and every other app
work as before. What you see of it is gone:

- The taskbar stays hidden, and with it Start and search (the Windows key and
  Ctrl+Esc open the launcher).
- Win+A opens the utilities, Win+N the sidebar, Win+Tab the dashboard and Win+X
  the power menu. Win+B, Win+C and Win+Z do nothing.
- Windows' notification banners are off; the shell shows its own.

The desktop's icons and wallpaper stay. Turning it off or uninstalling puts all
of this back; quitting the shell brings back the taskbar and the notifications.
If something goes wrong, open Task Manager (Ctrl+Shift+Esc) and use "Run new
task" to start `vaelestia-host.exe --restore` from the install folder: it gives
you the Windows desktop back.

</details>

<details>
<summary><b>Rounded corners</b></summary>

Windows draws every window's frame in `dwm.exe` and offers no setting for how
round it is, so this puts a small library of ours there, which gives it the
radius of the shell's own frame (the idea is that of Windhawk's "custom corner
radius" mod). Maximised and snapped windows stay square, menus keep theirs, and
Windows' own corners come back when the shell quits or crashes.

- It needs an administrator once, to add a scheduled task and a folder under
  `Program Files\Vaelestia Corners`; after that it starts without asking.
- The places it changes are not public, so their addresses come from the symbol
  file Microsoft publishes for your build (downloaded from
  `msdl.microsoft.com`, again after an update to `uDWM.dll`).
- If `dwm.exe` stops twice soon after it goes in, it stays out until Windows
  updates that file or you switch it on again. What it did is in
  `Program Files\Vaelestia Corners\corners.log`.
- Some security programs object to any library in `dwm.exe`. Do not run
  Windhawk's corner mod at the same time.

</details>

<details>
<summary><b>Mini taskbar</b></summary>

Push the pointer to the middle of the bottom edge. It lists the windows of the
current workspace: click to focus, click the focused one to minimise it, click a
minimised (dimmed) one to bring it back, middle-click to close. It hides when
the pointer leaves and while the launcher is open. It also comes up over
fullscreen apps (F11, videos, borderless games) while the rest of the shell stays
away; there the pointer has to rest on the edge a moment longer, and an app that
keeps itself above all others stays over it. Minimising a window brings the
taskbar up for a moment. On a workspace with no windows, the same edge opens the
launcher instead.

Right-click an icon for more: a new window of the app, minimise or restore,
maximise, float or tile, move to another workspace, open the file location, and
close that window or all of the app's.

Settings > Mini taskbar sets whether icons magnify under the pointer, whether it
stays visible, and its sizes. **Launcher button** (off to begin with) puts
Vaelestia's icon, on a round backdrop, first in the row; it opens the launcher.

</details>

<details>
<summary><b>Colours and wallpaper</b></summary>

`>scheme` and `>variant` in the launcher, or Settings > Wallpaper & style >
Colours. "Dynamic" takes its colours from the wallpaper.

`>wallpaper` in the launcher picks from `Pictures\Wallpapers`. Where OneDrive
has taken over your Pictures folder, both are looked in: the OneDrive one and
the plain one in your user folder.

Settings > Wallpaper & style > "Use the Windows wallpaper" (on to begin with)
hides the shell's wallpaper and shows the Windows desktop underneath, Wallpaper
Engine included. Wallpaper Engine keeps playing while the launcher and other
panels are open. Picking a wallpaper in the shell switches it off and shows
your pick; switch it back on for the Windows one. Your desktop icons stay on top
either way.

Settings > Wallpaper & style > "Change the Windows wallpaper too" (off to begin
with) also sets a picture you pick as Windows' own wallpaper, so it is there when
the shell is closed. Videos are left out, and Windows keeps the last picture if
you turn the switch off again.

Settings > Wallpaper & style > "Audio visualiser" draws bars along the bottom of
the desktop that move with whatever is playing, Wallpaper Engine's own sound
included: low notes on the left, high on the right. With the Windows wallpaper
shown, they sit between it and your desktop icons. It costs some processor time
while on.

Settings > Wallpaper & style > Transparency (work in progress) also blurs what is
behind the bar, the border, the panels and the Settings window. There is no blur
while Windows' "Transparency effects" (Settings > Personalisation > Colours) is
off.

</details>

<details>
<summary><b>Power</b></summary>

Both are on to begin with, and can be turned off in Settings > Windows or the
tray menu:

- **Allow power actions**: shut down, sleep, hibernate, restart, log out.
- **Idle actions**: the shell's own timers. It locks after 3 minutes without
  mouse or keyboard input, turns the screen off at 5 and sleeps at 10, unless
  media is playing or Keep awake is on. Windows' power settings apply too.

</details>

<details>
<summary><b>What works through Windows, and what does not</b></summary>

**Works:** apps (the Start menu's list), windows, the window preview,
notifications, the volume and brightness pop-ups, other apps' tray icons, volume
and default audio device, brightness, battery, Wi-Fi (join, forget,
auto-connect), Bluetooth (on/off, paired devices, forget) and media controls. A
laptop that stops charging below full (a battery care limit) shows as "Plugged
in, not charging".

The bell in the quick toggles silences notifications: the shell's pop-ups, and
Windows' own through its Do not disturb, which is switched back off when the
bell is, or when the shell quits.

The shell's file browser (to pick a profile picture or wallpaper) shows the
thumbnails and icons Explorer would, and leaves out names starting with a dot.

**Does not:**

- Screen recording, game mode, VPN providers: Linux tools, hidden from settings.
- Pairing or connecting a Bluetooth device, and joining a company (802.1X)
  network: the shell opens Windows' own panel.
- Lock screen and area picker are placeholders (`shims\README.md`).
- Listing Wi-Fi networks needs Windows' location permission.

</details>

<details>
<summary><b>Temperatures, graphics and other notes</b></summary>

The dashboard's CPU temperature is the warmest of the thermal zones the firmware
reports (the chip's own sensors need a kernel driver), so it can differ from
vendor tools by a few degrees. The GPU temperature is read from NVIDIA's driver;
other makes show none.

The shell renders on the graphics chip the primary screen is plugged into. On a
two-chip laptop the powerful one would cost more memory and threads for the same
picture. `QT_D3D_ADAPTER_INDEX` overrides the choice.

The Settings window has no title bar. Move it by its top edge (or Win+drag),
resize it by its sides and close it with the X inside.

Some background programs running as administrator (MSI's `OmApSvcBroker`) own
a tiny window that Windows focuses when you close an app, and no key reaches the
shell while it has the focus. The shell keeps an unseen window of its own above
it, and `focus.exe` takes the focus back if it gets through anyway.

**Stand-in tools:** the shell's QML runs `nmcli`, `ddcutil` and `caelestia`.
`src\tools\` builds small Windows programs with those names that answer the calls
it makes.

</details>

## Build it yourself

Needs Qt 6.9.3 (`C:\Qt\6.9.3\msvc2022_64`) and Visual Studio 2022. With
[Rust](https://rustup.rs) installed as well, the build includes Rust Edition
(Settings > Experiments, the code in `rust\`); without it everything else is
the same.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools\package.ps1
```

Then start `dist\vaelestia-shell.exe`. Add `-Shortcut` to the command above to
also get a Start menu entry. To make the installer (written to `dist-setup\`):

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools\installer.ps1
```

`tools\icon.ps1` rebuilds the program icon from the logo.
