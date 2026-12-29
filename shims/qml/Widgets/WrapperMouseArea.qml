// Quickshell.Widgets.WrapperMouseArea: a MouseArea sized to its child, which it
// stretches to fill itself minus `margin`.
import QtQuick

MouseArea {
    id: root

    default property alias content: holder.data
    property real margin: 0
    readonly property Item child: holder.children[0] ?? null

    implicitWidth: (child?.implicitWidth ?? 0) + margin * 2
    implicitHeight: (child?.implicitHeight ?? 0) + margin * 2

    onChildChanged: {
        if (child)
            child.anchors.fill = holder;
    }

    Item {
        id: holder

        anchors.fill: parent
        anchors.margins: root.margin
    }
}
