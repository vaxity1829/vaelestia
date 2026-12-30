pragma ComponentBehavior: Bound

// The mini taskbar along the bottom (shims/qs/modules/drawers/Dock.qml).
import QtQuick
import QtQuick.Layouts
import Caelestia.Config
import Caelestia.I18n
import Caelestia.Windows
import qs.modules.nexus.common

PageBase {
    id: root

    readonly property var options: WinShell.options
    readonly property bool shown: options.dockEnabled ?? true
    readonly property int iconSize: options.dockIconSize ?? 28
    readonly property int magnification: options.dockMagnification ?? 160

    title: Tr.tr("Mini taskbar")

    ColumnLayout {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        width: root.cappedWidth
        spacing: Tokens.spacing.extraSmall / 2

        SectionHeader {
            first: true
            text: Tr.tr("Mini taskbar")
        }

        ToggleRow {
            first: true
            text: Tr.tr("Show the mini taskbar")
            subtext: Tr.tr("The windows of this workspace, at the bottom of the screen")
            checked: root.shown
            onToggled: WinShell.set("dockEnabled", checked)
        }

        ToggleRow {
            text: Tr.tr("Launcher button")
            subtext: Tr.tr("Vaelestia's icon, first in the bar, opens the launcher")
            disabled: !root.shown
            checked: root.options.dockLauncher ?? false
            onToggled: WinShell.set("dockLauncher", checked)
        }

        ToggleRow {
            text: Tr.tr("Always visible")
            subtext: Tr.tr("Stays up, and maximised windows stop above it")
            disabled: !root.shown
            checked: root.options.dockAlwaysVisible ?? false
            onToggled: WinShell.set("dockAlwaysVisible", checked)
        }

        ToggleRow {
            text: Tr.tr("Available over fullscreen apps")
            subtext: Tr.tr("Move to the bottom edge to call it up")
            disabled: !root.shown
            checked: root.options.dockOverFullscreen ?? true
            onToggled: WinShell.set("dockOverFullscreen", checked)
        }

        ToggleRow {
            last: true
            text: Tr.tr("Appear when a window is minimised")
            disabled: !root.shown
            checked: root.options.dockPeek ?? true
            onToggled: WinShell.set("dockPeek", checked)
        }

        SectionHeader {
            text: Tr.tr("Icons")
        }

        ToggleRow {
            first: true
            text: Tr.tr("Magnify on hover")
            subtext: Tr.tr("Icons grow under the pointer and push their neighbours aside")
            disabled: !root.shown
            checked: root.options.dockMagnify ?? true
            onToggled: WinShell.set("dockMagnify", checked)
        }

        SliderRow {
            icon: "zoom_in"
            label: Tr.tr("Magnification")
            valueLabel: root.magnification + "%"
            enabled: root.shown && (root.options.dockMagnify ?? true)
            value: (root.magnification - 120) / 80
            onMoved: v => WinShell.set("dockMagnification", Math.round(120 + v * 80))
        }

        SliderRow {
            last: true
            icon: "photo_size_select_small"
            label: Tr.tr("Icon size")
            valueLabel: root.iconSize + " px"
            enabled: root.shown
            value: (root.iconSize - 20) / 28
            onMoved: v => WinShell.set("dockIconSize", Math.round(20 + v * 28))
        }
    }
}
