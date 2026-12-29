pragma ComponentBehavior: Bound

// New versions of Vaelestia (src/app/updates.cpp).
import QtQuick
import QtQuick.Layouts
import Vaelestia
import Caelestia.Config
import Caelestia.I18n
import qs.components
import qs.services
import qs.modules.nexus.common

PageBase {
    id: root

    readonly property string phase: Updates.state
    readonly property bool busy: phase === "checking" || phase === "downloading"

    title: Tr.tr("Updates")

    // Looked for on opening the page, so that the answer is already there.
    Component.onCompleted: Updates.check()

    ColumnLayout {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        width: root.cappedWidth
        spacing: Tokens.spacing.extraSmall / 2

        SectionHeader {
            first: true
            text: Tr.tr("Vaelestia %1").arg(Updates.current)
        }

        InfoRow {
            first: true
            icon: root.phase === "available" || root.phase === "downloading" ? "download" : root.phase === "failed" ? "error" : root.phase === "unset" ? "schedule" : "check_circle"
            label: {
                switch (root.phase) {
                case "unset":
                    return Tr.tr("Updates are coming soon");
                case "checking":
                    return Tr.tr("Checking for updates…");
                case "current":
                    return Tr.tr("Up to date");
                case "available":
                    return Tr.tr("Version %1 is available").arg(Updates.latest);
                case "downloading":
                    return Tr.tr("Downloading version %1… %2%").arg(Updates.latest).arg(Math.round(Updates.progress * 100));
                case "started":
                    return Tr.tr("The installer is open");
                case "failed":
                    return Tr.tr("Could not update");
                default:
                    return Tr.tr("Not checked yet");
                }
            }
            subtext: {
                switch (root.phase) {
                case "unset":
                    return Tr.tr("Where to get them from has not been set up yet");
                case "current":
                    return Tr.tr("Version %1 is the newest there is").arg(Updates.current);
                case "available":
                    return Tr.tr("You have %1").arg(Updates.current);
                case "started":
                    return Tr.tr("Follow it to finish updating");
                case "failed":
                    return Updates.error;
                default:
                    return "";
                }
            }
        }

        RowButton {
            last: true
            icon: root.phase === "available" ? "system_update_alt" : "refresh"
            text: root.phase === "available" ? Tr.tr("Download and install") : Tr.tr("Check for updates")
            disabled: root.busy || root.phase === "unset"
            onClicked: root.phase === "available" ? Updates.install() : Updates.check()
        }
    }
}
