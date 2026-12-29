import QtQuick
import QtQuick.Layouts
import Caelestia.Config
import qs.components

// One step of the installer, fading in over the last.
Item {
    id: root

    property bool current
    default property alias content: column.data

    anchors.fill: parent
    opacity: current ? 1 : 0
    visible: opacity > 0
    enabled: current

    // The one leaving goes at once: two pages of text through each other is a mess.
    Behavior on opacity {
        enabled: root.current

        Anim {
            type: Anim.DefaultEffects
        }
    }

    ColumnLayout {
        id: column

        anchors.fill: parent
        spacing: Tokens.spacing.small
    }
}
