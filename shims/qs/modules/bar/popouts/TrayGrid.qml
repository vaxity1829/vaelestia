pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Quickshell
import Quickshell.Services.SystemTray
import Caelestia.Config
import Caelestia.I18n
import qs.components
import qs.components.effects
import qs.services
import qs.utils

// The tray icons as a menu beside the bar, like Windows' own "hidden icons":
// Windows has far more of them than a column in the bar can hold. A left click
// is a left click on the icon and a right click opens the program's own menu.
ColumnLayout {
    id: root

    required property PopoutState popouts

    readonly property var icons: SystemTray.items.values.filter(i => i.status !== Status.Passive && !GlobalConfig.bar.tray.hiddenIcons.includes(i.id))
    property string pointedAt

    spacing: Tokens.spacing.small

    GridLayout {
        Layout.alignment: Qt.AlignHCenter
        columns: Math.min(5, Math.max(1, root.icons.length))
        columnSpacing: Tokens.spacing.extraSmall
        rowSpacing: Tokens.spacing.extraSmall

        Repeater {
            model: ScriptModel {
                values: root.icons
            }

            StyledRect {
                id: entry

                required property SystemTrayItem modelData
                readonly property string label: modelData.tooltipTitle || modelData.title || modelData.id

                Layout.preferredWidth: 40
                Layout.preferredHeight: 40
                radius: Tokens.rounding.medium

                StateLayer {
                    radius: parent.radius
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onContainsMouseChanged: {
                        if (containsMouse)
                            root.pointedAt = entry.label;
                        else if (root.pointedAt === entry.label)
                            root.pointedAt = "";
                    }
                    onClicked: event => {
                        if (event.button === Qt.LeftButton)
                            entry.modelData.activate();
                        else
                            entry.modelData.secondaryActivate();
                        // Out of the way of the window or menu that opens.
                        root.popouts.hasCurrent = false;
                    }
                }

                ColouredIcon {
                    anchors.centerIn: parent
                    implicitSize: 22
                    source: Icons.getTrayIcon(entry.modelData.id, entry.modelData.icon)
                    colour: Colours.palette.m3secondary
                    layer.enabled: Config.bar.tray.recolour
                }
            }
        }
    }

    // The name of the icon under the pointer, where Windows would show a tooltip.
    StyledText {
        Layout.fillWidth: true
        Layout.preferredWidth: 216
        Layout.maximumWidth: 216
        horizontalAlignment: Text.AlignHCenter
        elide: Text.ElideRight
        maximumLineCount: 1
        text: root.pointedAt.split("\n")[0] || Tr.tr("Background apps")
        color: Colours.palette.m3onSurfaceVariant
        font: Tokens.font.body.small
    }
}
