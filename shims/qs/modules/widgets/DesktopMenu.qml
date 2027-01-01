pragma ComponentBehavior: Bound

import QtQuick
import Quickshell
import Quickshell.Wayland
import Caelestia.Config
import Vaelestia
import qs.components
import qs.components.containers
import qs.components.effects
import qs.services
import qs.modules.guide
import qs.modules.nexus
import qs.modules.widgets

// The desktop's right click menu, in the shell's own look.
StyledWindow {
    id: win

    readonly property var menu: WidgetStore.menu
    // Every screen catches the click that closes it; one of them shows it.
    readonly property bool here: menu !== null && menu.screen === screen.name
    readonly property var target: menu?.uid ? WidgetStore.entry(menu.uid) : null
    // The widget clicked is one of a group, so the group is what is acted on.
    readonly property int many: menu?.uid && WidgetStore.picked.includes(menu.uid) ? WidgetStore.picked.length : 0
    readonly property var one: many ? null : target
    // Shaped by hand and on no grid yet.
    readonly property var loose: here && !menu.uid ? WidgetStore.loose(screen.name) : []
    // Put away only once it has drawn itself empty: a window keeps its last
    // picture, and would show the old menu where it was when next it came up.
    property bool lingering
    // The submenu showing: "add", "switch" or neither.
    property string sub
    // Where "Add widget" puts it.
    readonly property real atX: here ? menu.x / Math.max(1, width) : 0.5
    readonly property real atY: here ? menu.y / Math.max(1, height) : 0.5

    // Puts the menu away and does what was chosen. Here and not in the rows:
    // closing takes them, and their code, with it.
    function act(what: string, arg: var): void {
        const uid = menu?.uid ?? "";
        const entry = target;
        const place = [screen.name, atX, atY];
        WidgetStore.menu = null;
        switch (what) {
        case "customise":
            WidgetStore.edit(uid);
            break;
        case "free":
            WidgetStore.edit(uid);
            WidgetStore.freeTransform = true;
            break;
        case "flatten":
            entry.stick = null;
            entry.corners = null;
            break;
        case "raise":
            WidgetStore.raise(uid);
            break;
        case "duplicate":
            WidgetStore.duplicate(uid);
            break;
        case "lock":
            entry.locked = !entry.locked;
            break;
        case "remove":
            WidgetStore.remove(uid);
            break;
        case "off":
            WidgetStore.setOff(uid, true);
            break;
        case "undo":
            WidgetStore.undo();
            break;
        case "redo":
            WidgetStore.redo();
            break;
        case "duplicateMany":
            WidgetStore.group(WidgetStore.picked.map(id => WidgetStore.duplicate(id)));
            break;
        case "offMany":
            WidgetStore.setOffMany(WidgetStore.picked, true);
            break;
        case "removeMany":
            WidgetStore.removeMany(WidgetStore.picked);
            break;
        case "frame":
            WidgetStore.edit("");
            WidgetStore.framing(screen.name, arg);
            break;
        case "removeAll":
            WidgetStore.removeMany(WidgetStore.ids);
            break;
        case "add":
            WidgetStore.edit(WidgetStore.add(arg, ...place));
            break;
        case "edit":
            WidgetStore.edit("");
            break;
        case "settings":
            WindowFactory.create();
            break;
        case "guide":
            Guide.show();
            break;
        case "open":
            Desktop.open(arg);
            break;
        case "windows":
            Desktop.showWindowsMenu();
            break;
        }
    }

    name: "desktopmenu"
    visible: menu !== null || lingering
    // Clicks go straight through it on its way out.
    mask: menu !== null ? null : nothing
    WlrLayershell.layer: WlrLayer.Overlay
    WlrLayershell.exclusionMode: ExclusionMode.Ignore
    WlrLayershell.keyboardFocus: here ? WlrKeyboardFocus.OnDemand : WlrKeyboardFocus.None

    surfaceFormat.opaque: false

    anchors.top: true
    anchors.bottom: true
    anchors.left: true
    anchors.right: true

    // Made with the menu already wanted (see Widgets.qml).
    Component.onCompleted: lingering = menu !== null

    onMenuChanged: {
        closing.stop();
        sub = "";
        if (menu !== null) {
            emptied.stop();
            lingering = true;
        } else
            emptied.restart();
    }

    Region {
        id: nothing
    }

    Timer {
        id: emptied

        interval: 120
        onTriggered: win.lingering = false
    }

    // The submenu waits a moment before it goes: the pointer crosses other
    // rows on its way there.
    Timer {
        id: closing

        interval: 300
        onTriggered: win.sub = ""
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        focus: true
        Keys.onEscapePressed: WidgetStore.menu = null
        onPressed: event => {
            if (event.button === Qt.RightButton)
                WidgetStore.openMenu(win.screen.name, event.x, event.y, "");
            else
                WidgetStore.menu = null;
        }
    }

    Loader {
        active: win.here

        sourceComponent: Item {
            id: popup

            property real shown

            width: win.width
            height: win.height

            Component.onCompleted: shown = 1

            Behavior on shown {
                Anim {
                    type: Anim.DefaultSpatial
                }
            }

            Card {
                id: main

                // Kept on the screen, opening up or leftwards where it must.
                readonly property bool leftward: win.menu !== null && win.menu.x + width + 8 > win.width
                readonly property bool upward: win.menu !== null && win.menu.y + height + 8 > win.height

                x: win.menu ? Math.max(8, leftward ? win.menu.x - width : win.menu.x) : 0
                y: win.menu ? Math.max(8, upward ? win.menu.y - height : win.menu.y) : 0
                transformOrigin: leftward ? upward ? Item.BottomRight : Item.TopRight : upward ? Item.BottomLeft : Item.TopLeft
                scale: 0.7 + 0.3 * popup.shown
                opacity: Math.min(1, popup.shown * 1.4)

                // On one of several picked.
                MenuRow {
                    visible: win.many > 1
                    icon: "view_in_ar"
                    label: `Put ${win.many} widgets in a perspective`
                    onEntered: closing.start()
                    onClicked: win.act("frame", WidgetStore.picked.slice())
                }

                MenuRow {
                    visible: win.many > 1
                    icon: "content_copy"
                    label: `Duplicate ${win.many} widgets`
                    onEntered: closing.start()
                    onClicked: win.act("duplicateMany", null)
                }

                MenuRow {
                    visible: win.many > 1
                    icon: "visibility_off"
                    label: `Turn off ${win.many} widgets`
                    onEntered: closing.start()
                    onClicked: win.act("offMany", null)
                }

                MenuRow {
                    visible: win.many > 1
                    icon: "delete"
                    label: `Remove ${win.many} widgets`
                    danger: true
                    onEntered: closing.start()
                    onClicked: win.act("removeMany", null)
                }

                // On a widget.
                MenuRow {
                    visible: win.one !== null
                    icon: "tune"
                    label: "Customise"
                    onEntered: closing.start()
                    onClicked: win.act("customise", null)
                }

                MenuRow {
                    visible: win.one !== null
                    icon: "transform"
                    label: "Free transform"
                    onEntered: closing.start()
                    onClicked: win.act("free", null)
                }

                MenuRow {
                    visible: (win.one?.corners ?? null) !== null
                    icon: "crop_free"
                    label: "Flatten again"
                    onEntered: closing.start()
                    onClicked: win.act("flatten", null)
                }

                MenuRow {
                    visible: win.one !== null
                    icon: "flip_to_front"
                    label: "Bring to front"
                    onEntered: closing.start()
                    onClicked: win.act("raise", null)
                }

                MenuRow {
                    visible: win.one !== null
                    icon: "content_copy"
                    label: "Duplicate"
                    onEntered: closing.start()
                    onClicked: win.act("duplicate", null)
                }

                MenuRow {
                    visible: win.one !== null
                    icon: win.target?.locked ? "lock_open" : "lock"
                    label: win.target?.locked ? "Unlock" : "Lock in place"
                    onEntered: closing.start()
                    onClicked: win.act("lock", null)
                }

                MenuRow {
                    visible: win.one !== null
                    icon: "visibility_off"
                    label: "Turn off"
                    onEntered: closing.start()
                    onClicked: win.act("off", null)
                }

                MenuRow {
                    visible: win.one !== null
                    icon: "delete"
                    label: "Remove"
                    danger: true
                    onEntered: closing.start()
                    onClicked: win.act("remove", null)
                }

                Separator {
                    visible: win.target !== null
                }

                MenuRow {
                    id: addRow

                    icon: "add"
                    label: "Add widget"
                    submenu: true
                    open: win.sub === "add"
                    onEntered: {
                        closing.stop();
                        win.sub = "add";
                    }
                    onClicked: win.sub = "add"
                }

                MenuRow {
                    id: switchRow

                    visible: win.target === null && WidgetStore.ids.length > 0
                    icon: "toggle_on"
                    label: "Turn widgets on or off"
                    submenu: true
                    open: win.sub === "switch"
                    onEntered: {
                        closing.stop();
                        win.sub = "switch";
                    }
                    onClicked: win.sub = "switch"
                }

                MenuRow {
                    visible: win.loose.length > 0
                    icon: "view_in_ar"
                    label: "Put my widgets in a perspective"
                    onEntered: closing.start()
                    onClicked: win.act("frame", win.loose.slice())
                }

                MenuRow {
                    visible: WidgetStore.canUndo
                    icon: "undo"
                    label: "Undo widget change"
                    onEntered: closing.start()
                    onClicked: win.act("undo", null)
                }

                MenuRow {
                    visible: WidgetStore.canRedo
                    icon: "redo"
                    label: "Redo"
                    onEntered: closing.start()
                    onClicked: win.act("redo", null)
                }

                MenuRow {
                    icon: "edit"
                    label: "Edit widgets"
                    onEntered: closing.start()
                    onClicked: win.act("edit", null)
                }

                Separator {
                    visible: win.target === null
                }

                MenuRow {
                    visible: win.target === null
                    icon: "wallpaper"
                    label: "Wallpaper & style"
                    onEntered: closing.start()
                    onClicked: win.act("settings", null)
                }

                MenuRow {
                    visible: win.target === null
                    icon: "desktop_windows"
                    label: "Display settings"
                    onEntered: closing.start()
                    onClicked: win.act("open", "ms-settings:display")
                }

                MenuRow {
                    visible: win.target === null
                    icon: "palette"
                    label: "Personalise"
                    onEntered: closing.start()
                    onClicked: win.act("open", "ms-settings:personalization")
                }

                MenuRow {
                    visible: win.target === null
                    icon: "terminal"
                    label: "Open Terminal"
                    onEntered: closing.start()
                    onClicked: win.act("open", "wt.exe")
                }

                MenuRow {
                    visible: win.target === null
                    icon: "help"
                    label: "Guide"
                    onEntered: closing.start()
                    onClicked: win.act("guide", null)
                }

                Separator {
                    visible: more.visible
                }

                MenuRow {
                    id: more

                    visible: win.target === null && Desktop.hasWindowsDesktop()
                    icon: "more_horiz"
                    label: "More options"
                    hint: "Shift + right click"
                    onEntered: closing.start()
                    onClicked: win.act("windows", null)
                }
            }

            Card {
                id: kinds

                readonly property real beside: main.x + main.width + 4

                wanted: win.sub === "add"
                visible: grown > 0.01
                opacity: Math.min(1, grown) * popup.shown
                scale: 0.85 + 0.15 * grown
                x: beside + width + 8 > win.width ? main.x - width - 4 : beside
                y: Math.max(8, Math.min(main.y + addRow.y, win.height - height - 8))
                onHoveredChanged: {
                    if (hovered)
                        closing.stop();
                }

                Repeater {
                    model: WidgetCatalog.order

                    MenuRow {
                        required property string modelData

                        implicitWidth: 200
                        icon: WidgetCatalog.types[modelData].icon
                        label: WidgetCatalog.types[modelData].name
                        onClicked: win.act("add", modelData)
                    }
                }
            }

            // Each widget's switch. The menu stays open, for several in a row.
            Card {
                id: switches

                readonly property real beside: main.x + main.width + 4

                wanted: win.sub === "switch"
                visible: grown > 0.01
                opacity: Math.min(1, grown) * popup.shown
                scale: 0.85 + 0.15 * grown
                x: beside + width + 8 > win.width ? main.x - width - 4 : beside
                y: Math.max(8, Math.min(main.y + switchRow.y, win.height - height - 8))
                onHoveredChanged: {
                    if (hovered)
                        closing.stop();
                }

                MenuRow {
                    implicitWidth: 240
                    icon: WidgetStore.allOff ? "toggle_off" : "toggle_on"
                    label: "Show widgets"
                    hint: WidgetStore.allOff ? "Off" : "On"
                    onClicked: WidgetStore.allOff = !WidgetStore.allOff
                }

                Separator {
                    implicitWidth: 240
                }

                Repeater {
                    model: WidgetStore.ids

                    MenuRow {
                        required property string modelData
                        readonly property var entry: WidgetStore.entries[modelData] ?? null
                        readonly property bool on: !(entry?.off ?? true)

                        implicitWidth: 240
                        icon: on ? "toggle_on" : "toggle_off"
                        label: WidgetStore.title(modelData)
                        hint: on ? "On" : "Off"
                        onClicked: {
                            if (!on)
                                WidgetStore.allOff = false;
                            WidgetStore.setOff(modelData, on);
                        }
                    }
                }

                Separator {
                    implicitWidth: 240
                }

                MenuRow {
                    implicitWidth: 240
                    icon: "delete_sweep"
                    label: "Remove all widgets"
                    danger: true
                    onClicked: win.act("removeAll", null)
                }
            }
        }
    }

    component Card: Item {
        id: card

        default property alias rows: list.data
        property bool wanted: true
        property real grown: wanted ? 1 : 0
        readonly property alias hovered: over.hovered

        width: list.implicitWidth + Tokens.padding.small * 2
        height: list.implicitHeight + Tokens.padding.small * 2

        Behavior on grown {
            Anim {
                type: Anim.FastSpatial
            }
        }

        HoverHandler {
            id: over
        }

        Elevation {
            anchors.fill: back
            radius: back.radius
            level: 3
        }

        StyledRect {
            id: back

            anchors.fill: parent
            radius: Tokens.rounding.medium
            color: Colours.palette.m3surfaceContainer
        }

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
        }

        // Each row slides in by itself: the column's own transition was cut
        // off when rows above came or went, and left the ones under them blank.
        Column {
            id: list

            x: Tokens.padding.small
            y: Tokens.padding.small
            spacing: 2
        }
    }
    component Separator: Item {
        implicitWidth: 310
        implicitHeight: 9

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            x: 8
            width: parent.width - 16
            height: 1
            color: Colours.palette.m3outlineVariant
        }
    }
}
