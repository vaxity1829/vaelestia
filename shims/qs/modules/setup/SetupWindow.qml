pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Caelestia.Config
import qs.components

// The installer and uninstaller (src/app/setup.cpp, given here as `setup`),
// in the shell's own look, title bar included: where to put it, a few options,
// a progress bar, and done.
Window {
    id: window

    // setup.state: 0 ready, 1 working, 2 done, 3 failed.
    readonly property bool working: setup.state === 1
    // Running as the uninstaller, or asked to remove from the installer.
    property bool removal
    readonly property bool removing: setup.uninstalling || removal
    readonly property bool updating: setup.installedVersion !== ""
    readonly property bool downgrading: setup.downgrading
    readonly property string verb: downgrading ? "Downgrade" : updating ? "Update" : "Install"

    // Which page of questions; the switches' positions.
    property int page
    property var choices: setup.defaults
    property bool removeSettings
    readonly property bool everyone: choices.scope === "all"
    readonly property bool replacing: choices.replaceExplorer === true
    readonly property string folder: everyone ? setup.allUsersFolder : setup.folder
    readonly property bool blocked: !everyone && setup.folderProblem !== ""

    function choose(name: string, value: var): void {
        const next = Object.assign({}, choices);
        next[name] = value;
        choices = next;
    }

    // Enter: whatever the accented button would do.
    function advance(): void {
        if (setup.state !== 0 || removing || blocked)
            return;
        if (page === 0)
            page = 1;
        else
            setup.install(choices);
    }

    function back(): void {
        if (setup.state !== 0)
            return;
        page = 0;
        removal = false;
    }

    width: 760
    height: 560
    visible: true
    // One solid colour to the edges; Windows rounds the window itself.
    color: shellTheme.m3surface
    flags: Qt.Window | Qt.FramelessWindowHint
    title: removing ? "Uninstall Vaelestia" : "Vaelestia Setup"

    // Not halfway through: that would leave half an install.
    onClosing: close => {
        if (working)
            close.accepted = false;
    }

    SetupTheme {
        id: shellTheme
    }

    Shortcut {
        sequence: "Escape"
        onActivated: window.close()
    }

    Shortcut {
        sequences: ["Return", "Enter"]
        onActivated: window.advance()
    }

    Shortcut {
        sequence: "Alt+Left"
        onActivated: window.back()
    }

    // Title bar
    Item {
        id: titleBar

        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: 52

        MouseArea {
            anchors.fill: parent
            onPressed: window.startSystemMove()
        }

        RowLayout {
            anchors.left: parent.left
            anchors.leftMargin: Tokens.padding.large + Tokens.padding.extraSmall
            anchors.verticalCenter: parent.verticalCenter
            spacing: Tokens.spacing.medium

            SetupLogo {
                implicitWidth: 24
                implicitHeight: 17
                topColour: shellTheme.m3primary
                bottomColour: shellTheme.m3onSurface
            }

            SetupText {
                theme: shellTheme
                text: window.title
                font: Tokens.font.title.small
            }
        }

        RowLayout {
            anchors.right: parent.right
            anchors.rightMargin: Tokens.padding.medium
            anchors.verticalCenter: parent.verticalCenter
            spacing: Tokens.spacing.extraSmall

            TitleButton {
                theme: shellTheme
                icon: "remove"
                onClicked: window.showMinimized()
            }

            TitleButton {
                theme: shellTheme
                icon: "close"
                danger: true
                disabled: window.working
                onClicked: window.close()
            }
        }
    }

    // While it works: the icon, and the bar beside it.
    RowLayout {
        anchors.centerIn: parent
        spacing: Tokens.spacing.large
        visible: window.working

        SetupLogo {
            implicitWidth: 56
            implicitHeight: 40
            topColour: shellTheme.m3primary
            bottomColour: shellTheme.m3onSurface
        }

        SetupProgress {
            Layout.preferredWidth: 320
            value: setup.progress
            colour: shellTheme.m3primary
            track: shellTheme.m3surfaceContainerHighest
        }
    }

    Item {
        id: pages

        anchors.top: titleBar.bottom
        anchors.bottom: footer.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: 40
        anchors.rightMargin: 40
        anchors.bottomMargin: Tokens.spacing.medium

        // Where
        SetupPage {
            current: setup.state === 0 && !window.removing && window.page === 0

            Heading {
                theme: shellTheme
                title: window.verb + " Vaelestia"
                detail: window.updating ? "Version " + setup.installedVersion + " is installed. This is version " + setup.version + (window.downgrading ? ", which is older." : ".") : "Version " + setup.version
            }

            // Going back to an older one: said before anything is done.
            StyledRect {
                Layout.fillWidth: true
                Layout.bottomMargin: Tokens.spacing.small
                visible: window.downgrading
                implicitHeight: warning.implicitHeight + Tokens.padding.medium * 2
                radius: Tokens.rounding.medium
                color: shellTheme.m3errorContainer

                RowLayout {
                    id: warning

                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.leftMargin: Tokens.padding.large
                    anchors.rightMargin: Tokens.padding.large
                    spacing: Tokens.spacing.medium

                    SetupIcon {
                        theme: shellTheme
                        color: shellTheme.m3onErrorContainer
                        size: 24
                        text: "warning"
                    }

                    SetupText {
                        Layout.fillWidth: true
                        theme: shellTheme
                        color: shellTheme.m3onErrorContainer
                        text: "This is a downgrade. Newer features will go away, and settings or widgets saved by " + setup.installedVersion + " may be lost."
                        font: Tokens.font.body.small
                        wrapMode: Text.Wrap
                    }
                }
            }

            Choice {
                name: "me"
                title: "Install for me"
                detail: "Only your account"
            }

            Choice {
                name: "all"
                title: "Install for everyone"
                detail: setup.canInstallForAll ? "Every account on this PC; Windows asks for permission" : "Run Vaelestia-Setup.exe to choose this"
                disabled: !setup.canInstallForAll
            }

            SetupText {
                Layout.topMargin: Tokens.spacing.medium
                theme: shellTheme
                color: shellTheme.m3onSurfaceVariant
                text: "Folder"
                font: Tokens.font.label.medium
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Tokens.spacing.small

                StyledRect {
                    Layout.fillWidth: true
                    implicitHeight: 40
                    radius: Tokens.rounding.medium
                    color: shellTheme.m3surfaceContainerHigh

                    TextInput {
                        id: folderInput

                        anchors.fill: parent
                        anchors.leftMargin: Tokens.padding.large
                        anchors.rightMargin: Tokens.padding.large
                        verticalAlignment: TextInput.AlignVCenter
                        text: window.folder
                        readOnly: window.everyone
                        color: readOnly ? shellTheme.m3onSurfaceVariant : shellTheme.m3onSurface
                        selectionColor: shellTheme.m3primary
                        selectedTextColor: shellTheme.m3onPrimary
                        font: Tokens.font.body.medium
                        renderType: TextInput.NativeRendering
                        selectByMouse: true
                        clip: true
                        onTextEdited: setup.folder = text
                        // A long path shows from its start, not its end.
                        onTextChanged: {
                            if (!activeFocus)
                                cursorPosition = 0;
                        }
                        Component.onCompleted: cursorPosition = 0
                    }
                }

                SetupButton {
                    theme: shellTheme
                    text: "Browse"
                    disabled: window.everyone
                    onClicked: {
                        setup.chooseFolder();
                        folderInput.text = Qt.binding(() => window.folder);
                    }
                }
            }

            SetupText {
                Layout.fillWidth: true
                theme: shellTheme
                color: window.blocked ? shellTheme.m3error : shellTheme.m3onSurfaceVariant
                text: window.blocked ? setup.folderProblem : "Needs " + setup.requiredMB + " MB. " + setup.freeSpace(window.folder) + "."
                font: Tokens.font.body.small
                wrapMode: Text.Wrap
            }

            Item {
                Layout.fillHeight: true
            }
        }

        // Options
        SetupPage {
            current: setup.state === 0 && !window.removing && window.page === 1

            Heading {
                theme: shellTheme
                title: "Options"
                detail: "You can change these later in Settings."
            }

            Flickable {
                id: list

                Layout.fillWidth: true
                Layout.fillHeight: true
                contentHeight: rows.implicitHeight
                boundsBehavior: Flickable.StopAtBounds
                clip: true

                ColumnLayout {
                    id: rows

                    width: list.width
                    spacing: 0

                    Toggle {
                        name: "tiling"
                        icon: "view_quilt"
                        title: "Tile windows like Hyprland"
                        detail: "Windows share the screen. The focus follows the pointer"
                    }

                    Toggle {
                        name: "roundCorners"
                        icon: "rounded_corner"
                        title: "Round window corners"
                        detail: "Like the shell's. Windows asks for permission"
                    }

                    Toggle {
                        name: "replaceExplorer"
                        icon: "swap_horiz"
                        title: "Replace Explorer"
                    }

                    Toggle {
                        name: "hideTaskbar"
                        icon: "bottom_panel_close"
                        title: "Hide the Windows taskbar"
                        locked: window.replacing
                        checked: window.replacing || window.choices.hideTaskbar === true
                    }

                    Toggle {
                        name: "autostart"
                        icon: "power_settings_new"
                        title: "Start with Windows"
                        locked: window.replacing
                        checked: window.replacing || window.choices.autostart === true
                    }

                    Toggle {
                        name: "windowsKey"
                        icon: "keyboard_command_key"
                        title: "Windows key opens the launcher"
                    }

                    Toggle {
                        name: "shortcuts"
                        icon: "keyboard"
                        title: "Window shortcuts"
                    }

                    Toggle {
                        name: "startMenu"
                        icon: "apps"
                        title: "Start menu shortcut"
                    }

                    Toggle {
                        name: "desktop"
                        icon: "desktop_windows"
                        title: "Desktop shortcut"
                    }
                }
            }
        }

        // Uninstall
        SetupPage {
            current: setup.state === 0 && window.removing

            Heading {
                theme: shellTheme
                title: "Uninstall Vaelestia"
                detail: "The Windows desktop and taskbar come back."
            }

            SetupText {
                Layout.fillWidth: true
                theme: shellTheme
                text: setup.uninstalling ? setup.folder : setup.installedFolder
                elide: Text.ElideMiddle
            }

            SetupOption {
                theme: shellTheme
                icon: "delete_sweep"
                title: "Also delete my settings"
                checked: window.removeSettings
                onToggled: value => window.removeSettings = value
            }

            Item {
                Layout.fillHeight: true
            }
        }

        // Done, or failed
        SetupPage {
            current: setup.state === 2 || setup.state === 3

            Heading {
                theme: shellTheme
                title: setup.state === 3 ? "That did not work" : window.removing ? "Vaelestia has been removed" : window.downgrading ? "Vaelestia has been downgraded" : window.updating ? "Vaelestia is up to date" : "Vaelestia is installed"
                detail: setup.state === 3 ? setup.error : window.removing ? "" : window.replacing ? "It takes Explorer's place from the next time you sign in." : "Right-click its icon in the tray for options."
            }

            Item {
                Layout.fillHeight: true
            }
        }
    }

    // Already installed: it can be taken away from here too.
    SetupButton {
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        anchors.leftMargin: 40
        anchors.bottomMargin: Tokens.padding.large + Tokens.padding.small
        height: 40
        visible: setup.state === 0 && !window.removing && window.page === 0 && setup.installedFolder !== ""
        theme: shellTheme
        text: "Uninstall"
        onClicked: window.removal = true
    }

    // The buttons along the bottom
    RowLayout {
        id: footer

        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.rightMargin: 40
        anchors.bottomMargin: Tokens.padding.large + Tokens.padding.small
        height: 40
        spacing: Tokens.spacing.small

        SetupButton {
            visible: setup.state === 0 && (window.removal || (!window.removing && window.page > 0))
            theme: shellTheme
            text: "Back"
            onClicked: window.back()
        }

        SetupButton {
            visible: setup.state === 0 && !window.removal && (window.removing || window.page === 0)
            theme: shellTheme
            text: "Cancel"
            onClicked: window.close()
        }

        SetupButton {
            visible: setup.state === 0 && !window.removing
            theme: shellTheme
            filled: true
            danger: window.downgrading && window.page > 0
            text: window.page === 0 ? "Next" : window.verb
            disabled: window.blocked
            onClicked: window.advance()
        }

        SetupButton {
            visible: setup.state === 0 && window.removing
            theme: shellTheme
            filled: true
            text: "Uninstall"
            onClicked: setup.uninstall({
                settings: window.removeSettings
            })
        }

        SetupButton {
            visible: setup.state === 2 || setup.state === 3
            theme: shellTheme
            filled: setup.state === 2 && window.removing
            text: "Close"
            onClicked: window.close()
        }

        SetupButton {
            visible: setup.state === 3
            theme: shellTheme
            filled: true
            text: "Try again"
            onClicked: window.removing ? setup.uninstall({
                settings: window.removeSettings
            }) : setup.install(window.choices)
        }

        SetupButton {
            visible: setup.state === 2 && !window.removing
            theme: shellTheme
            filled: true
            text: "Open Vaelestia"
            onClicked: setup.launch()
        }
    }

    component Toggle: SetupOption {
        property string name

        theme: shellTheme
        checked: window.choices[name] === true
        onToggled: value => window.choose(name, value)
    }

    // One of the two kinds of install, with a round mark.
    component Choice: Item {
        id: choice

        property string name
        property string title
        property string detail
        property bool disabled
        readonly property bool selected: (window.choices.scope === "all") === (name === "all")

        Layout.fillWidth: true
        implicitHeight: 52
        opacity: disabled ? 0.45 : 1

        onSelectedChanged: {
            if (selected)
                chosen.restart();
        }

        SetupStateLayer {
            radius: Tokens.rounding.medium
            color: shellTheme.m3onSurface
            disabled: choice.disabled
            onClicked: window.choose("scope", choice.name)
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: Tokens.padding.medium
            anchors.rightMargin: Tokens.padding.medium
            spacing: Tokens.spacing.large

            // The round mark: the dot springs in and the ring gives a little.
            Item {
                implicitWidth: 22
                implicitHeight: 22

                Rectangle {
                    id: ring

                    anchors.centerIn: parent
                    width: 20
                    height: 20
                    radius: 10
                    color: "transparent"
                    border.width: 2
                    border.color: choice.selected ? shellTheme.m3primary : shellTheme.m3onSurfaceVariant
                    antialiasing: true

                    Behavior on border.color {
                        CAnim {}
                    }
                }

                Rectangle {
                    anchors.centerIn: parent
                    width: 10
                    height: 10
                    radius: 5
                    color: shellTheme.m3primary
                    scale: choice.selected ? 1 : 0
                    visible: scale > 0.05 // a smoothed edge leaves a speck at none
                    antialiasing: true

                    Behavior on scale {
                        NumberAnimation {
                            duration: choice.selected ? 360 : 160
                            easing.type: choice.selected ? Easing.OutBack : Easing.InCubic
                            easing.overshoot: 2.6
                        }
                    }
                }

                ParallelAnimation {
                    id: chosen

                    SequentialAnimation {
                        NumberAnimation {
                            target: ring
                            property: "scale"
                            to: 0.72
                            duration: 90
                            easing.type: Easing.OutQuad
                        }

                        NumberAnimation {
                            target: ring
                            property: "scale"
                            to: 1
                            duration: 340
                            easing.type: Easing.OutBack
                            easing.overshoot: 2.4
                        }
                    }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0

                SetupText {
                    theme: shellTheme
                    text: choice.title
                }

                SetupText {
                    Layout.fillWidth: true
                    theme: shellTheme
                    color: shellTheme.m3onSurfaceVariant
                    text: choice.detail
                    font: Tokens.font.body.small
                    elide: Text.ElideRight
                }
            }
        }
    }

    component TitleButton: StyledRect {
        id: button

        required property var theme
        property string icon
        property bool danger
        property bool disabled

        signal clicked

        implicitWidth: 34
        implicitHeight: 34
        radius: Tokens.rounding.full
        color: layer.containsMouse && danger && !disabled ? button.theme.m3errorContainer : button.theme.m3surface

        SetupStateLayer {
            id: layer

            color: button.danger ? button.theme.m3onErrorContainer : button.theme.m3onSurface
            disabled: button.disabled
            onClicked: button.clicked()
        }

        // Drawn, not set from the icon font: a line of text does not centre on a
        // whole pixel, which left the signs above the middle of their highlight.
        Item {
            id: sign

            readonly property color colour: layer.containsMouse && button.danger && !button.disabled ? button.theme.m3onErrorContainer : button.theme.m3onSurfaceVariant

            anchors.fill: parent
            opacity: button.disabled ? 0.38 : 1

            Rectangle {
                visible: button.icon === "remove"
                x: (parent.width - width) / 2
                y: (parent.height - height) / 2
                width: 12
                height: 2
                radius: 1
                color: sign.colour
            }

            Repeater {
                model: button.icon === "close" ? [45, -45] : []

                Rectangle {
                    required property int modelData

                    x: (sign.width - width) / 2
                    y: (sign.height - height) / 2
                    width: 14
                    height: 2
                    radius: 1
                    rotation: modelData
                    antialiasing: true
                    color: sign.colour
                }
            }
        }
    }

    component Heading: ColumnLayout {
        id: heading

        required property var theme
        property string title
        property string detail

        Layout.fillWidth: true
        Layout.bottomMargin: Tokens.spacing.small
        spacing: Tokens.spacing.extraSmall

        SetupText {
            theme: heading.theme
            text: heading.title
            font: Tokens.font.headline.small
        }

        SetupText {
            Layout.fillWidth: true
            visible: heading.detail !== ""
            theme: heading.theme
            color: heading.theme.m3onSurfaceVariant
            text: heading.detail
            wrapMode: Text.Wrap
        }
    }
}
