pragma ComponentBehavior: Bound

import QtQuick
import Caelestia.Config
import qs.components
import qs.services
import qs.modules.widgets

// The picked perspective grid's settings, in the floating panel.
FloatingPanel {
    id: root

    required property string uid
    readonly property var guide: WidgetStore.guideEntry(uid)

    readonly property var rows: [
        {
            section: "Cells"
        },
        {
            key: "cols",
            label: "Across",
            kind: "slider",
            from: 1,
            to: 48,
            step: 1
        },
        {
            key: "rows",
            label: "Down",
            kind: "slider",
            from: 1,
            to: 48,
            step: 1
        },
        {
            section: "Look"
        },
        {
            key: "style",
            label: "Drawn as",
            kind: "choice",
            options: [["lines", "Lines"], ["dots", "Dots"], ["outline", "Outline"]]
        },
        {
            key: "colour",
            label: "Colour",
            kind: "colour"
        },
        {
            key: "strength",
            label: "Strength",
            kind: "slider",
            from: 0.05,
            to: 1,
            percent: true
        },
        {
            key: "line",
            label: "Thickness",
            kind: "slider",
            from: 0.5,
            to: 8,
            step: 0.5
        },
        {
            key: "extend",
            label: "Run the lines on past it",
            kind: "toggle"
        },
        {
            section: "What it does"
        },
        {
            key: "lay",
            label: "Widgets dragged over it lie flat on it",
            kind: "toggle"
        },
        {
            key: "carry",
            label: "Widgets on it move and reshape with it",
            kind: "toggle"
        },
        {
            key: "snap",
            label: "Corners and widgets catch on its lines",
            kind: "toggle"
        },
        {
            key: "keep",
            label: "Stays on the desktop after editing",
            kind: "toggle"
        },
        {
            key: "shown",
            label: "Shown",
            kind: "toggle"
        },
        {
            key: "locked",
            label: "Locked in place",
            kind: "toggle"
        }
    ]

    // Left for right across the screen: a left wall makes the right one.
    function mirror(): void {
        const [a, b, c, d] = guide.corners;
        guide.corners = [[1 - b[0], b[1]], [1 - a[0], a[1]], [1 - d[0], d[1]], [1 - c[0], c[1]]];
    }

    icon: "view_in_ar"
    title: WidgetStore.guideTitle(uid)
    contentHeight: scroll.contentHeight

    onUidChanged: nudge()

    Flickable {
        id: scroll

        anchors.fill: parent
        contentWidth: width
        contentHeight: all.implicitHeight
        boundsBehavior: Flickable.StopAtBounds

        Column {
            id: all

            width: scroll.width
            spacing: Tokens.spacing.medium

            StyledText {
                text: "Shape"
                color: Colours.palette.m3primary
                font: Tokens.font.label.medium
            }

            Flow {
                width: parent.width
                spacing: 6

                Repeater {
                    model: WidgetStore.guideShapes

                    Chip {
                        required property var modelData

                        label: modelData.name
                        active: JSON.stringify(root.guide?.corners ?? null) === JSON.stringify(modelData.corners)
                        onClicked: root.guide.corners = JSON.parse(JSON.stringify(modelData.corners))
                    }
                }

                Chip {
                    icon: "flip"
                    label: "Mirror"
                    onClicked: root.mirror()
                }
            }

            Repeater {
                model: root.rows

                SettingControl {
                    required property var modelData

                    width: all.width
                    row: modelData
                    value: modelData.key && root.guide ? root.guide[modelData.key] : null
                    onChanged: v => {
                        if (root.guide)
                            root.guide[modelData.key] = v;
                    }
                }
            }

            Flow {
                width: parent.width
                spacing: 6
                topPadding: Tokens.padding.medium

                Chip {
                    icon: "content_copy"
                    label: "Duplicate"
                    onClicked: WidgetStore.guide = WidgetStore.duplicateGuide(root.uid)
                }

                Chip {
                    icon: "add"
                    label: "Another"
                    onClicked: WidgetStore.guide = WidgetStore.addGuide("flat", root.guide.screen, null)
                }

                Chip {
                    icon: "delete"
                    label: "Delete"
                    danger: true
                    onClicked: WidgetStore.removeGuide(root.uid)
                }
            }
        }
    }
}
