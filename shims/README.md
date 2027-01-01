# QML stand-ins

`qml\` stays byte-identical to upstream (see `qml\PROVENANCE.md`). What Windows or
Qt 6.9 cannot run as written lives here.

- `qml\`: Quickshell types that are written in QML.
- `qs\`: merged over the upstream tree at build time. A file with the same name as
  an upstream file replaces it.

| File | Why |
| --- | --- |
| `qs\modules\lock\Lock.qml` | Lock screen not ported; empty stand-in. |
| `qs\modules\areapicker\AreaPicker.qml` | Needs screencopy; not ported. |
| `qs\modules\windowinfo\WindowInfo.qml` | Needs screencopy; not ported. |
| `qs\components\controls\DoubleSpinBox.qml` | The Qt type arrives in 6.11. |
| `qs\components\controls\Menu.qml` | A closed menu still caught clicks, covering options of other drop-downs. |
| `qs\components\effects\Elevation.qml` | Qt 6.9's `RectangularShadow` has no per-corner radius; corner radii are ignored. |
| `qs\daemons\IdleInhibit.qml` | Keep awake follows Windows' power settings: on when Windows is set never to sleep. |
| `qs\services\Wallpapers.qml` | With no folder chosen, lists both Pictures folders: the one in the user's folder and OneDrive's. |
| `qs\modules\bar\popouts\kblayout\KbLayoutModel.qml` | Windows' input layouts instead of XKB's. |
| `qs\modules\drawers\ContentWindow.qml` | Also brings the volume and brightness pop-up over fullscreen apps. |
| `qs\modules\widgets\` | Desktop widgets and the desktop's right click menu (Windows only). `src\main.cpp` loads it beside the shell; the click comes from `src\app\desktop.cpp`; the widgets are kept in `~\.config\caelestia\widgets.json`. |
| `qs\modules\setup\` | The installer and uninstaller windows (Windows only). `SetupLogo`, `SetupStateLayer` and `SetupSwitch` are upstream's `Logo`, `StateLayer` and `StyledSwitch` with the colours passed in: `qs.services` would start the shell's services inside the installer. |
