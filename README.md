# Vaelestia

A port of the Caelestia shell to Windows 11, by @Vaxity1829.

**Caelestia Shell was created by [Soramane](https://github.com/soramanew) and the
[caelestia-dots](https://github.com/caelestia-dots/shell) contributors.** The design and the
shell itself are theirs; Vaelestia is a modified version, under the same GPL-3.0 licence.

The upstream QML in `qml\` is
unmodified; the Windows parts are in `src\` and `shims\`.

## Install it

`Vaelestia-Setup.exe` is a step-by-step installer. It needs no Qt or C++
runtime on the PC. It asks who it is for:

- **Install for me** (default): into `%LOCALAPPDATA%\Programs\Vaelestia`, or a
  folder you choose. No administrator rights.
- **Install for everyone**: into `Program Files\Vaelestia`. Windows asks for
  administrator permission.

It then offers the switches below, plus Start menu and desktop shortcuts and
"Start with Windows". Running a newer one updates the copy that is there and
keeps your choices. Uninstall from Windows' list of installed apps: that also
turns off "Replace Explorer" and "Start with Windows", and keeps your settings
unless you say otherwise. The file is not signed, so Windows or an antivirus may
warn about it. `vaelestia-shell.exe --setup --preview` shows
the installer's pages without changing anything.

Releases also carry `Vaelestia-<version>-portable.zip`, with no installer:
extract it somewhere it can stay and run `vaelestia-shell.exe`.

To make one:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools\installer.ps1
```

It is written to `dist-setup\`.

## Updates

The shell looks once an hour, and on Settings > Updates, for a newer
`Vaelestia-Setup.exe` in this repository's releases. That needs the repository to
be public and to have a release.

## Run it from the source

Needs Qt 6.9.3 (`C:\Qt\6.9.3\msvc2022_64`) and Visual Studio 2022 to build.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools\package.ps1
```

Then start `dist\vaelestia-shell.exe`. Add `-Shortcut` to the command above to
also get a Start menu entry. The menu (right-click the shell's icon in the tray
at the bottom of the bar; the arrow there opens the tray icons as a menu) has
Quit, Restart and the switches below.

## Taking over from Windows

| Menu item | Default | What it does |
| --- | --- | --- |
| Windows key opens the launcher | on | A lone tap no longer opens Start. Win+E, Win+Tab and the rest stay with Windows. |
| Round window corners like the shell's | on | See "Rounded corners". |
| Hide the Windows taskbar | on | Comes back when the shell quits or crashes. |
| Keep windows from minimising | off | Removes minimise buttons and undoes any minimising. Borderless fullscreen games are left alone. |
| Replace Explorer's taskbar and menus | off | See below. |

While a window running as administrator has focus, the Windows key still opens
Start.

### Replacing Explorer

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

## Rounded corners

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

## Mini taskbar
Push the pointer to the middle of the bottom edge. It lists the windows of the
current workspace: click to focus, click the focused one to minimise it, click a
minimised (dimmed) one to bring it back, middle-click to close. It hides when
the pointer leaves and while the launcher is open. It also comes up over
fullscreen apps (F11, videos, borderless games) while the rest of the shell stays
away; there the pointer has to rest on the edge a moment longer, and an app that
keeps itself above all others stays over it.
Minimising a window brings the taskbar up for a moment.

## Temperatures and graphics

The dashboard's CPU temperature is the warmest of the thermal zones the firmware
reports (the chip's own sensors need a kernel driver), so it can differ from
vendor tools by a few degrees. The GPU temperature is read from NVIDIA's driver;
other makes show none.

The shell renders on the graphics chip the primary screen is plugged into. On a
two-chip laptop the powerful one would cost more memory and threads for the same
picture. `QT_D3D_ADAPTER_INDEX` overrides the choice.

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
| Win+Arrows, Win+Shift+Arrows | Focus, or snap, a window |
| Win+left-drag, Win+right-drag | Move, or resize, a window |

Windows of other workspaces are cloaked, as Windows does with those of its other
virtual desktops: a busy program cannot hold up the switch. Alt+Tab lists them
all, and picking one goes to its workspace. They come back when the shell quits,
or if it dies. Win+L stays with Windows, and windows of programs running as
administrator may not follow their workspace.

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

The Settings window has no title bar. Move it by its top edge (or Win+drag),
resize it by its sides and close it with the X inside. `tools\icon.ps1` rebuilds
the program icon from the logo.

Some background programs running as administrator (MSI's `OmApSvcBroker`) own
a tiny window that Windows focuses when you close an app, and no key reaches the
shell while it has the focus. The shell keeps an unseen window of its own above
it, and `focus.exe` takes the focus back if it gets through anyway.

## Power

Both are on to begin with, and can be turned off in Settings > Windows or the
tray menu:

- **Allow power actions**: shut down, sleep, hibernate, restart, log out.
- **Idle actions**: the shell's own timers. It locks after 3 minutes without
  mouse or keyboard input, turns the screen off at 5 and sleeps at 10, unless
  media is playing or Keep awake is on. Windows' power settings apply too.

## What works through Windows

Apps (the Start menu's list), windows, the window preview, notifications, the
volume and brightness pop-ups,
other apps' tray icons, volume and default audio device, brightness, battery,
Wi-Fi (join, forget, auto-connect), Bluetooth (on/off, paired devices, forget),
media controls. A laptop that stops charging below full (a battery care limit)
shows as "Plugged in, not charging".

The bell in the quick toggles silences notifications: the shell's pop-ups, and
Windows' own through its Do not disturb, which is switched back off when the
bell is, or when the shell quits.

The shell's file browser (to pick a profile picture or wallpaper) shows the
thumbnails and icons Explorer would, and leaves out names starting with a dot.

## Colours and wallpaper

Settings > Wallpaper & style > Transparency (work in progress) also blurs what is behind the bar,
the border, the panels and the Settings window. There is no blur while Windows'
"Transparency effects" (Settings > Personalisation > Colours) is off.

`>scheme` and `>variant` in the launcher, or Settings > Wallpaper & style >
Colours. "Dynamic" takes its colours from the wallpaper.

Settings > Wallpaper & style > "Use the Windows wallpaper" hides the shell's
wallpaper and shows the Windows desktop underneath, Wallpaper Engine included,
with its icons still clickable. Wallpaper Engine keeps playing while the
launcher and other panels are open.

Settings > Wallpaper & style > "Audio visualiser" draws bars along the bottom of
the desktop that move with whatever is playing, Wallpaper Engine's own sound
included: low notes on the left, high on the right. With the Windows wallpaper
shown, they sit between it and your desktop icons. It costs some processor time
while on.

## What does not

- Screen recording, game mode, VPN providers: Linux tools, hidden from settings.
- Pairing or connecting a Bluetooth device, and joining a company (802.1X)
  network: the shell opens Windows' own panel.
- Lock screen and area picker are placeholders (`shims\README.md`).
- Listing Wi-Fi networks needs Windows' location permission.

## Stand-in tools

The shell's QML runs `nmcli`, `ddcutil` and `caelestia`. `src\tools\` builds
small Windows programs with those names that answer the calls it makes.
