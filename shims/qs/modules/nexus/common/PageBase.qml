pragma ComponentBehavior: Bound

// Windows copy of qml/modules/nexus/common/PageBase.qml: with Reset to default at
// the foot of a page that says what it resets (resetGroup).
import QtQuick
import QtQuick.Layouts
import Caelestia.Config
import Caelestia.I18n
import Caelestia.Windows
import qs.components
import qs.components.containers
import qs.components.controls
import qs.services
import qs.modules.nexus

ColumnLayout {
    id: root

    required property string title
    required property NexusState nState
    property bool isSubPage
    property string resetGroup
    readonly property int cappedWidth: Math.min(Tokens.sizes.nexus.maxContentWidth, width)
    readonly property alias flickable: flickable

    default property Item contentChild

    spacing: Tokens.spacing.extraLargeIncreased

    MouseArea { // Prevent clicks from reaching flickable
        z: 1
        implicitWidth: header.implicitWidth
        implicitHeight: header.implicitHeight - Layout.bottomMargin
        Layout.bottomMargin: -flickable.topMargin // Extra height to block clicks on flickable top margin
        onClicked: focus = true

        RowLayout {
            id: header

            spacing: Tokens.spacing.largeIncreased

            Loader {
                visible: active
                active: root.isSubPage
                asynchronous: true
                sourceComponent: IconButton {
                    icon: "arrow_back"
                    font: Tokens.font.icon.medium
                    type: IconButton.Tonal
                    isRound: true
                    inactiveColour: Colours.tPalette.m3surfaceContainerHigh
                    inactiveOnColour: Colours.palette.m3onSurfaceVariant
                    onClicked: root.nState.closeSubPage()
                }
            }

            StyledText {
                Layout.fillWidth: true
                text: root.title
                font: Tokens.font.title.large
                elide: Text.ElideRight
            }
        }
    }

    VerticalFadeFlickable {
        id: flickable

        Layout.fillWidth: true
        Layout.fillHeight: true

        Layout.topMargin: -topMargin
        topMargin: Tokens.padding.large
        bottomMargin: Tokens.padding.extraLarge

        contentHeight: (root.contentChild?.implicitHeight ?? 0) + (reset.active ? reset.height + Tokens.spacing.extraLargeIncreased : 0)
        contentItem.children: [root.contentChild, reset]

        TapHandler {
            onTapped: flickable.focus = true
        }

        Loader {
            id: reset

            active: root.resetGroup !== ""
            x: (root.width - width) / 2
            y: (root.contentChild?.implicitHeight ?? 0) + Tokens.spacing.extraLargeIncreased
            width: root.cappedWidth
            height: item?.implicitHeight ?? 0
            z: item?.z ?? 0

            sourceComponent: DialogRowButton {
                rootParent: flickable
                openHeight: Math.min(rootParent.height * 0.8, 280)
                icon: "restart_alt"
                label: Tr.tr("Reset to default")
                header: Tr.tr("Reset these settings?")
                acceptLabel: Tr.tr("Reset")
                onAccepted: WinShell.resetToDefaults(root.resetGroup)

                content: StyledText {
                    text: root.resetGroup === "wallpaper" ? Tr.tr("Wallpaper, style and colours go back to how they were when first installed. \"Use the Windows wallpaper\" turns on. This cannot be undone.") : root.resetGroup === "windows" ? Tr.tr("The switches on this page go back to how they were when first installed, except Replace Explorer and Start with Windows. Rounded corners turn on, which may ask for permission.") : Tr.tr("The settings on this page go back to how they were when first installed. This cannot be undone.")
                    color: Colours.palette.m3onSurfaceVariant
                    font: Tokens.font.body.small
                    wrapMode: Text.WordWrap
                    verticalAlignment: Text.AlignVCenter
                }
            }
        }    }
}
