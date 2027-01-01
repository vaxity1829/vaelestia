pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects
import Quickshell
import Quickshell.Widgets
import Caelestia.Config
import Caelestia.State
import Caelestia.Windows
import qs.components
import qs.services

// The mini taskbar. It rises from the bottom edge while the pointer is there
// (or stays up) and lists the windows of the workspace: click to bring one up,
// click the one in use to minimise it, middle click to close it, right click
// for more (DockMenu.qml). It shows
// itself for a moment when a window is minimised. Its settings are on the
// Settings page of the same name. It can lead with a button that opens the
// launcher. Without that, a workspace with no windows has nothing to list, and
// the edge opens the launcher instead.
Item {
    id: root

    required property ShellScreen screen
    required property ScreenState screenState
    required property bool fullscreen
    required property real edge // thickness of the border below

    readonly property var monitor: Hypr.monitorFor(screen)
    readonly property var workspace: {
        const special = monitor?.lastIpcObject.specialWorkspace?.name;
        return special ? Hypr.workspaces.values.find(w => w.name === special) : monitor?.activeWorkspace;
    }
    // By address, so that icons keep their places as the focus moves.
    readonly property var windows: [...(workspace?.toplevels.values ?? [])].sort((a, b) => (a.lastIpcObject.address ?? "").localeCompare(b.lastIpcObject.address ?? ""))

    // ── Its settings ──
    readonly property var options: WinShell.options
    readonly property bool enabledInSettings: options.dockEnabled ?? true
    readonly property bool alwaysVisible: options.dockAlwaysVisible ?? false
    readonly property bool magnify: options.dockMagnify ?? true
    readonly property real magnification: magnify ? (options.dockMagnification ?? 160) / 100 : 1
    readonly property int iconSize: options.dockIconSize ?? 28
    readonly property bool launcherButton: (options.dockLauncher ?? false) && Config.launcher.enabled
    // Where the windows start in the row, and how many icons it has in all.
    readonly property int first: launcherButton ? 1 : 0
    readonly property int count: first + windows.length

    readonly property int entrySize: iconSize + 16
    readonly property real gap: Tokens.spacing.extraSmall
    // The strip kept free of maximised windows while it is always there.
    readonly property int reserved: enabledInSettings && alwaysVisible ? entrySize + Tokens.padding.small * 2 : 0
    // How far the magnifying has come in, 0 to 1, and where the pointer is
    // along the bar, from its middle.
    // The pointer on the bar or anywhere under it: between and beside the
    // icons too, down to the screen's last row, which the edge's own strip sees.
    readonly property bool over: hover.hovered || (trigger.hovered && Math.abs(pointer) <= width / 2 + Tokens.padding.small)
    property real zoom: magnify && over ? 1 : 0
    property real pointer
    // How far magnified icons stand above the bar.
    readonly property real overflow: Math.max(0, Math.ceil(entrySize * (magnification - 1)) - Tokens.padding.small) * zoom

    readonly property bool hovered: trigger.hovered || hover.hovered
    readonly property bool allowed: enabledInSettings && !screenState.launcher && count > 0 && (!fullscreen || (options.dockOverFullscreen ?? true))
    readonly property bool launches: enabledInSettings && Config.launcher.enabled && !fullscreen && count === 0
    // Not over a fullscreen app, which it would cover.
    readonly property bool pinned: alwaysVisible && !fullscreen
    property bool wanted
    property real offsetScale: (wanted || pinned || menu.shown) && allowed ? 0 : 1
    // The right-click menu, for the window's input mask: it stands above the bar.
    readonly property bool menuOpen: menu.shown
    readonly property rect menuRect: Qt.rect(menu.x, menu.y, menu.width, menu.height)

    // Which windows are minimised, to notice one going down. Switching workspace
    // changes the list without any window having done so.
    readonly property string minimizedState: windows.map(w => `${w.lastIpcObject.address}:${w.lastIpcObject.hidden ? 1 : 0}`).join(" ")
    property string previousState

    onWantedChanged: if (wanted)
        screenState.dockShows++

    // Asked for by the guide: up long enough to be looked at.
    Connections {
        function onDockAskChanged(): void {
            if (!root.allowed)
                return;
            root.wanted = true;
            shownOff.restart();
        }

        target: root.screenState
    }

    Timer {
        id: shownOff

        interval: 3000
        onTriggered: if (!root.hovered)
            root.wanted = false
    }

    function closeMenu(): void {
        menu.shown = false;
        if (!hovered)
            wanted = false;
    }

    // Its window closed by other means.
    onWindowsChanged: if (menu.shown && !windows.includes(menu.target))
        closeMenu()

    // As on a Mac: the icon under the pointer is largest, its neighbours less
    // so. Worked out from where each rests, so that growing does not move the
    // goalposts.
    function scaleOf(index: int): real {
        if (zoom <= 0)
            return 1;
        const slot = entrySize + gap;
        const rest = (index + 0.5 - count / 2) * slot;
        const near = Math.abs(pointer - rest) / (slot * 2.4);
        return near >= 1 ? 1 : 1 + (magnification - 1) * zoom * (1 + Math.cos(Math.PI * near)) / 2;
    }

    onMinimizedStateChanged: {
        const before = previousState;
        previousState = minimizedState;
        if ((options.dockPeek ?? true) && allowed && windows.some(w => w.lastIpcObject.hidden && before.includes(`${w.lastIpcObject.address}:0`))) {
            wanted = true;
            peek.restart();
        }
    }
    onHoveredChanged: {
        if (hovered) {
            leave.stop();
            enter.start();
        } else {
            enter.stop();
            leave.start();
        }
    }
    // Stays down after the launcher closes, until the pointer comes back.
    onAllowedChanged: if (!allowed) {
        menu.shown = false;
        wanted = false;
    }
    // Minimising a fullscreen window ends fullscreen as well.
    onFullscreenChanged: if (!peek.running)
        wanted = false

    visible: offsetScale < 1
    implicitWidth: row.width + Tokens.padding.medium * 2
    implicitHeight: entrySize + Tokens.padding.small * 2
    width: implicitWidth
    height: implicitHeight

    Behavior on zoom {
        NumberAnimation {
            duration: 140
            easing.type: Easing.OutCubic
        }
    }

    // Up quickly with a slight overshoot; down quicker still, gathering speed.
    Behavior on offsetScale {
        id: slide

        Anim {
            readonly property bool rising: slide.targetValue === 0

            duration: rising ? Tokens.anim.durations.expressiveFastSpatial : Tokens.anim.durations.small
            easing: rising ? Tokens.anim.expressiveDefaultSpatial : Tokens.anim.standardAccel
        }
    }

    // Eases when windows come and go; follows the icons while they magnify.
    Behavior on implicitWidth {
        enabled: root.zoom === 0

        Anim {
            type: Anim.DefaultSpatial
        }
    }

    Timer {
        id: enter

        // Longer over a fullscreen app, where the bottom edge gets brushed, and
        // before the launcher, which takes the keyboard.
        interval: root.fullscreen || root.launches ? 150 : 30
        onTriggered: {
            if (root.launches)
                root.screenState.launcher = true;
            else
                root.wanted = root.allowed;
        }
    }

    // Long enough to rise and be glimpsed.
    Timer {
        id: peek

        interval: 350
        onTriggered: if (!root.hovered)
            root.wanted = false
    }

    Timer {
        id: leave

        interval: 120
        onTriggered: root.wanted = false
    }

    // The bottom edge of the screen, under the dock and somewhat beyond it. It
    // is positioned against the panels' area, not the dock, which moves.
    Item {
        parent: root.parent
        x: (parent.width - width) / 2
        y: parent.height - 1
        width: Math.max(root.implicitWidth, parent.width * 0.5)
        height: root.edge + 1

        HoverHandler {
            id: trigger

            onPointChanged: if (hovered)
                root.pointer = point.scenePosition.x - root.mapToItem(null, root.width / 2, 0).x
        }
    }

    Row {
        id: row

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Tokens.padding.small
        spacing: root.gap

        // The launcher's button: Vaelestia's star on a disc of its own, so that
        // it is not taken for one of the windows.
        Item {
            id: launcher

            readonly property real zoomed: root.scaleOf(0)
            readonly property bool pointed: root.over && Math.abs(root.pointer - (x + width / 2 - row.width / 2)) <= (width + root.gap) / 2

            function press(): void {
                root.wanted = false;
                root.screenState.launcher = true;
            }

            anchors.bottom: parent.bottom
            visible: root.launcherButton
            width: root.entrySize * zoomed
            height: width

            MouseArea {
                id: launch

                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: launcher.press()
            }

            // Down to the screen's bottom edge, as under the other icons.
            MouseArea {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.bottom
                height: Tokens.padding.small + root.edge
                cursorShape: Qt.PointingHandCursor
                onClicked: launcher.press()
            }

            StyledRect {
                id: disc

                // Drawn once at its largest and scaled down, like the icons.
                readonly property real largest: Math.ceil((root.iconSize + 8) * root.magnification)

                anchors.centerIn: parent
                anchors.verticalCenterOffset: -2 * launcher.zoomed
                width: largest
                height: largest
                radius: largest / 2
                color: launcher.pointed ? Qt.tint(Colours.palette.m3primary, Qt.alpha(Colours.palette.m3onPrimary, launch.pressed ? 0.2 : 0.1)) : Colours.palette.m3primary
                scale: (root.iconSize + 8) * launcher.zoomed / largest * (launch.pressed ? 0.9 : 1)

                Logo {
                    anchors.centerIn: parent
                    width: parent.width * 0.8
                    height: width
                    topColour: Colours.palette.m3onPrimary
                    bottomColour: Colours.palette.m3onPrimary
                }
            }
        }

        Repeater {
            model: root.windows

            StyledRect {
                id: entry

                required property var modelData
                required property int index

                readonly property bool minimized: modelData.lastIpcObject.hidden ?? false
                readonly property bool current: !minimized && Hypr.activeToplevel === modelData
                readonly property real zoomed: root.scaleOf(root.first + index)

                function press(button: int): void {
                    if (button === Qt.RightButton) {
                        root.wanted = true;
                        menu.middle = entry.mapToItem(root, entry.width / 2, 0).x;
                        menu.open(entry.modelData);
                        return;
                    }
                    root.closeMenu();
                    const action = button === Qt.MiddleButton ? "closewindow" : entry.current ? "minimizewindow" : "focuswindow";
                    Hypr.dispatch(`${action} address:${entry.modelData.lastIpcObject.address}`);
                }

                // None for a moment, as the row is rebuilt.
                anchors.bottom: parent ? parent.bottom : undefined
                width: root.entrySize * zoomed
                height: width
                radius: Tokens.rounding.medium * zoomed
                // Worked out from where the pointer is, not left to each icon to
                // notice: one that misses the pointer leaving stays lit.
                readonly property bool pointed: root.over && Math.abs(root.pointer - (x + width / 2 - row.width / 2)) <= (width + root.gap) / 2

                // The box marks the window in use, until the pointer is on the bar.
                // The line below stays. A box as large as a magnified icon would
                // stick out above the bar, so there is none while magnifying: the
                // icon growing says which one it is.
                color: pointed && !root.magnify ? Qt.alpha(Colours.palette.m3onSurface, area.pressed ? 0.16 : 0.08) : current && !root.over && root.zoom === 0 ? Colours.palette.m3secondaryContainer : "transparent"

                MouseArea {
                    id: area

                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
                    cursorShape: Qt.PointingHandCursor
                    onClicked: event => entry.press(event.button)
                }

                // The strip between the icon and the screen's bottom edge is
                // the icon's too, so the pointer can simply be thrown down.
                MouseArea {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.bottom
                    height: Tokens.padding.small + root.edge
                    acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
                    cursorShape: Qt.PointingHandCursor
                    onClicked: event => entry.press(event.button)
                }

                IconImage {
                    // Drawn once at its largest and scaled down, so that it
                    // stays sharp without being redrawn as the pointer moves.
                    readonly property int largest: Math.ceil(root.iconSize * root.magnification)

                    anchors.centerIn: parent
                    anchors.verticalCenterOffset: -2 * entry.zoomed
                    implicitSize: largest
                    sourceSize: Qt.size(largest, largest)
                    mipmap: true
                    scale: root.iconSize * entry.zoomed / largest
                    source: `image://icon/${entry.modelData.lastIpcObject.exe ?? ""}`

                    // Darker while minimised, and still solid: nothing behind
                    // the icon shows through it.
                    layer.enabled: entry.minimized
                    layer.smooth: true
                    layer.mipmap: true
                    layer.effect: MultiEffect {
                        colorization: 0.55
                        colorizationColor: "black"
                    }
                }

                // Long for the window in use, a dot for the others, none when
                // minimised.
                StyledRect {
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 2
                    implicitWidth: entry.current ? 16 : 5
                    implicitHeight: 3
                    radius: Tokens.rounding.full
                    color: entry.current ? Colours.palette.m3primary : Colours.palette.m3outline
                    visible: !entry.minimized

                    Behavior on implicitWidth {
                        Anim {}
                    }
                }
            }
        }
    }

    DockMenu {
        id: menu

        // Over the icon it was asked of, kept on the screen.
        property real middle

        x: Math.max(Tokens.padding.small - root.x, Math.min(root.parent.width - root.x - width - Tokens.padding.small, middle - width / 2))
        y: -height - Tokens.spacing.medium
        onDone: root.closeMenu()
    }

    // The bar, what stands above it while magnified, and what lies under it down
    // to the screen's bottom edge. On top, and passes the pointer on to the
    // icons beneath.
    Item {
        y: -root.overflow
        width: root.width
        height: root.height + root.overflow + root.edge

        HoverHandler {
            id: hover

            margin: Tokens.padding.small
            onPointChanged: if (hovered)
                root.pointer = point.scenePosition.x - root.mapToItem(null, root.width / 2, 0).x
        }
    }
}
