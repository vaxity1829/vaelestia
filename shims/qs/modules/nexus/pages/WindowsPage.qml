pragma ComponentBehavior: Bound

// The switches that make this a Windows shell. The tray menu has them too.
import QtQuick
import QtQuick.Layouts
import Caelestia.Config
import Caelestia.I18n
import Caelestia.Windows
import qs.modules.nexus.common
import qs.modules.widgets

PageBase {
    id: root

    readonly property var options: WinShell.options

    title: Tr.tr("Windows")

    ColumnLayout {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        width: root.cappedWidth
        spacing: Tokens.spacing.extraSmall / 2

        SectionHeader {
            first: true
            text: Tr.tr("Window management")
        }

        ToggleRow {
            first: true
            text: Tr.tr("Tile windows like Hyprland")
            subtext: Tr.tr("Windows share the screen and the focus follows the pointer. Win+Alt+Space floats one")
            checked: root.options.hyprlandTiling ?? false
            onToggled: WinShell.set("hyprlandTiling", checked)
        }

        ToggleRow {
            text: Tr.tr("Round window corners")
            subtext: Tr.tr("As round as the shell's own. Windows asks for permission the first time")
            checked: root.options.roundCorners ?? false
            onToggled: WinShell.set("roundCorners", checked)
        }

        ToggleRow {
            text: Tr.tr("Window shortcuts")
            subtext: Tr.tr("Win+1 to 0 workspaces, Win+Q close, Win+drag to move and resize")
            checked: root.options.windowShortcuts ?? false
            onToggled: WinShell.set("windowShortcuts", checked)
        }

        ToggleRow {
            last: true
            text: Tr.tr("Keep windows from minimising")
            checked: root.options.keepFromMinimising ?? false
            onToggled: WinShell.set("keepFromMinimising", checked)
        }

        SectionHeader {
            text: Tr.tr("Desktop")
        }

        ToggleRow {
            first: true
            text: Tr.tr("Shell menu on the desktop's right click")
            subtext: Tr.tr("Desktop icons keep Windows' own menu, and so does Shift + right click")
            checked: root.options.desktopMenu ?? false
            onToggled: WinShell.set("desktopMenu", checked)
        }

        RowButton {
            last: true
            icon: "widgets"
            text: Tr.tr("Edit desktop widgets")
            subtext: Tr.tr("Clock, lyrics, what's playing and more")
            onClicked: WidgetStore.edit("")
        }

        SectionHeader {
            text: Tr.tr("In place of Explorer")
        }

        ToggleRow {
            first: true
            text: Tr.tr("Replace Explorer")
            subtext: Tr.tr("Vaelestia is the Windows shell from the next sign-in. Apps still work")
            checked: root.options.replaceExplorer ?? false
            onToggled: WinShell.set("replaceExplorer", checked)
        }

        ToggleRow {
            text: Tr.tr("Windows key opens the launcher")
            checked: root.options.windowsKeyOpensLauncher ?? false
            onToggled: WinShell.set("windowsKeyOpensLauncher", checked)
        }

        ToggleRow {
            text: Tr.tr("Hide the Windows taskbar")
            disabled: root.options.replaceExplorer ?? false
            checked: (root.options.replaceExplorer ?? false) || (root.options.hideTaskbar ?? false)
            onToggled: WinShell.set("hideTaskbar", checked)
        }

        ToggleRow {
            last: true
            text: Tr.tr("Start with Windows")
            disabled: root.options.replaceExplorer ?? false
            checked: root.options.startWithWindows ?? false
            onToggled: WinShell.set("startWithWindows", checked)
        }

        SectionHeader {
            text: Tr.tr("Power")
        }

        ToggleRow {
            first: true
            text: Tr.tr("Allow power actions")
            subtext: Tr.tr("Shut down, restart, sleep and log out from the shell")
            checked: root.options.allowPowerActions ?? false
            onToggled: WinShell.set("allowPowerActions", checked)
        }

        ToggleRow {
            last: true
            text: Tr.tr("Run the shell's idle actions")
            subtext: Tr.tr("Its own lock and screen timeouts, on top of Windows'")
            checked: root.options.idleActions ?? false
            onToggled: WinShell.set("idleActions", checked)
        }
    }
}
