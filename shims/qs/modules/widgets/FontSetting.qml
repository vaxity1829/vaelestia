pragma ComponentBehavior: Bound

import QtQuick
import Caelestia.Config
import qs.components
import qs.components.controls
import qs.services
import qs.modules.widgets

// Which of the installed typefaces, or the theme's own.
Column {
    id: root

    property string label
    property string value
    property bool open

    readonly property var shown: {
        if (!open)
            return [];
        const want = search.item?.text.toLowerCase() ?? "";
        const all = [""].concat(WidgetStyle.families);
        return want ? all.filter(f => f.toLowerCase().includes(want)) : all;
    }

    signal picked(value: string)

    spacing: Tokens.spacing.small

    // Opened low in a panel, the list would be under its edge: bring it up.
    onHeightChanged: {
        if (open)
            later.restart();
    }

    // Once the column has made room for it.
    Timer {
        id: later

        interval: 30
        onTriggered: {
            let view = root.parent;
            while (view && view.contentY === undefined)
                view = view.parent;
            if (!view)
                return;
            const top = root.mapToItem(view.contentItem, 0, 0).y;
            const want = Math.min(top, top + root.height - view.height);
            if (want <= view.contentY)
                return;
            glide.target = view;
            glide.to = want;
            glide.restart();
        }
    }

    Anim {
        id: glide

        property: "contentY"
        type: Anim.DefaultSpatial
    }

    Item {
        width: parent.width
        height: 32

        StyledText {
            anchors.verticalCenter: parent.verticalCenter
            text: root.label
        }

        Chip {
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            icon: root.open ? "expand_less" : "expand_more"
            label: root.value || "Theme's"
            onClicked: root.open = !root.open
        }
    }

    Loader {
        id: search

        width: parent.width
        active: root.open
        visible: active

        sourceComponent: StyledTextField {
            verticalPadding: Tokens.padding.small
            placeholderText: "Search typefaces"
            leadingIcon: "search"
            Component.onCompleted: forceActiveFocus()
        }
    }

    // At either end of the list the wheel stops here, or the whole panel
    // would scroll on with it.
    MouseArea {
        width: parent.width
        height: list.height
        visible: root.open
        acceptedButtons: Qt.NoButton
        onWheel: event => event.accepted = true

        ListView {
            id: list

            width: parent.width
            height: root.open ? Math.min(220, contentHeight) : 0
            clip: true
            model: root.shown
            boundsBehavior: Flickable.StopAtBounds

            delegate: StyledRect {
                id: row

                required property string modelData
                readonly property bool chosen: root.value === modelData

                width: ListView.view.width
                height: 34
                radius: Tokens.rounding.small
                color: chosen ? Colours.palette.m3secondaryContainer : "transparent"

                StyledText {
                    anchors.fill: parent
                    anchors.leftMargin: Tokens.padding.medium
                    anchors.rightMargin: Tokens.padding.medium
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    text: row.modelData || "The theme's typeface"
                    color: row.chosen ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface
                    // Each name in its own face.
                    font.family: row.modelData || WidgetStyle.sans
                    font.pointSize: 12
                    renderType: Text.QtRendering
                }

                StateLayer {
                    color: Colours.palette.m3onSurface
                    onClicked: {
                        root.picked(row.modelData);
                        root.open = false;
                    }
                }
            }
        }
    }
}
