// Windows copy of qml/modules/nexus/pages/AboutPage.qml: without the Linux CLI and Quickshell versions.
import QtQuick
import QtQuick.Layouts
import Quickshell.Io
import Caelestia
import Caelestia.Config
import Caelestia.I18n
import Caelestia.Windows
import qs.components
import qs.services
import qs.utils
import qs.modules.guide
import qs.modules.nexus.common

PageBase {
    id: root

    // Plugin support is not wired up yet; always 0 for now
    readonly property int pluginCount: 0

    property string quickshellVersion
    property string cliVersion

    title: Tr.tr("About")

    ColumnLayout {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        width: root.cappedWidth
        spacing: Tokens.spacing.extraSmall / 2

        // Hero
        ConnectedRect {
            Layout.fillWidth: true
            first: true
            last: true
            implicitHeight: hero.implicitHeight + Tokens.padding.extraLarge * 2

            ColumnLayout {
                id: hero

                anchors.centerIn: parent
                width: parent.width - Tokens.padding.largeIncreased * 2
                spacing: Tokens.spacing.small

                AnimatedLogo {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.preferredWidth: implicitWidth
                    Layout.preferredHeight: implicitHeight
                }

                StyledText {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.topMargin: Tokens.spacing.small
                    text: "Vaelestia"
                    font: Tokens.font.headline.builders.large.width(110).build()
                }

                StyledText {
                    Layout.alignment: Qt.AlignHCenter
                    text: CUtils.version ? `v${CUtils.version}` : "…"
                    color: Colours.palette.m3onSurfaceVariant
                    font: Tokens.font.body.medium
                }

                StyledText {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.topMargin: Tokens.spacing.small
                    text: "Caelestia Shell was created by Soramane (caelestia-dots)"
                    color: Colours.palette.m3primary
                    font: Tokens.font.body.medium
                }

                StyledText {
                    Layout.alignment: Qt.AlignHCenter
                    text: "Modified and ported to Windows by @Vaxity1829"
                    color: Colours.palette.m3onSurfaceVariant
                    font: Tokens.font.body.medium
                }
            }
        }

        // System
        SectionHeader {
            text: Tr.tr("System")
        }

        InfoRow {
            first: true
            label: Tr.tr("Hostname")
            value: SysInfo.hostname
        }

        InfoRow {
            label: Tr.trCtx("Device", "system model name")
            value: SysInfo.device
        }

        InfoRow {
            label: Tr.tr("Distro")
            value: SysInfo.osPrettyName || SysInfo.osName
        }

        InfoRow {
            label: Tr.tr("Kernel")
            value: SysInfo.kernel
        }

        InfoRow {
            last: true
            // TRANSLATORS: BIOS or UEFI firmware version
            label: Tr.tr("Firmware")
            value: SysInfo.firmware
        }

        // Software
        SectionHeader {
            text: Tr.tr("Software")
        }

        InfoRow {
            first: true
            label: Tr.trCtx("Shell", "the caelestia shell itself, not a unix shell")
            value: CUtils.version || "…"
        }

        InfoRow {
            last: true
            label: "Qt"
            value: CUtils.qtVersion || "…"
        }

        // Plugins
        SectionHeader {
            text: Tr.tr("Plugins")
        }

        InfoRow {
            first: true
            last: true
            label: Tr.tr("Loaded plugins")
            value: root.pluginCount.toString()
        }

        // The guide
        SectionHeader {
            text: Tr.tr("Help")
        }

        RowButton {
            first: true
            last: true
            icon: "help"
            text: Tr.tr("Guide")
            subtext: Tr.tr("How the shell works, step by step")
            trailingIcon: "chevron_right"
            onClicked: Guide.show()
        }

        // Reset
        SectionHeader {
            text: Tr.tr("Reset")
        }

        InfoRow {
            first: true
            label: Tr.tr("Settings as first installed")
            subtext: Tr.tr("Replace Explorer and Start with Windows stay")
        }

        DialogRowButton {
            rootParent: root.flickable
            openHeight: Math.min(rootParent.height * 0.8, 260)
            icon: "restart_alt"
            label: Tr.tr("Reset to default")
            header: Tr.tr("Reset to default?")
            acceptLabel: Tr.tr("Reset")
            onAccepted: WinShell.resetToDefaults()

            content: StyledText {
                text: Tr.tr("Everything goes back to how it was when first installed, with rounded corners on (Windows may ask for permission). This cannot be undone.")
                color: Colours.palette.m3onSurfaceVariant
                font: Tokens.font.body.small
                wrapMode: Text.WordWrap
                verticalAlignment: Text.AlignVCenter
            }
        }
    }
}
