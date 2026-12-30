pragma ComponentBehavior: Bound

import QtQuick
import Caelestia.Config
import qs.components
import qs.components.controls
import qs.components.filedialog
import qs.services
import qs.modules.widgets

// One row of a widget's settings, made from its line in the catalogue.
Item {
    id: root

    required property var row
    required property var value

    signal changed(value: var)

    implicitHeight: loader.item?.implicitHeight ?? 0

    Loader {
        id: loader

        width: parent.width
        sourceComponent: ({
                section: sectionRow,
                choice: choiceRow,
                toggle: toggleRow,
                slider: sliderRow,
                colour: colourRow,
                font: fontRow,
                text: textRow,
                file: fileRow
            })[root.row.section ? "section" : root.row.kind] ?? null
    }

    Component {
        id: sectionRow

        StyledText {
            topPadding: Tokens.padding.medium
            text: root.row.section
            color: Colours.palette.m3primary
            font: Tokens.font.label.medium
        }
    }

    Component {
        id: choiceRow

        Column {
            spacing: Tokens.spacing.small

            StyledText {
                text: root.row.label
            }

            Flow {
                width: parent.width
                spacing: 6

                Repeater {
                    model: root.row.options

                    Chip {
                        required property var modelData

                        label: modelData[1]
                        active: root.value === modelData[0]
                        onClicked: root.changed(modelData[0])
                    }
                }
            }
        }
    }

    Component {
        id: toggleRow

        Item {
            implicitHeight: Math.max(28, name.implicitHeight)

            StyledText {
                id: name

                anchors.verticalCenter: parent.verticalCenter
                anchors.left: parent.left
                anchors.right: toggle.left
                anchors.rightMargin: Tokens.spacing.medium
                wrapMode: Text.Wrap
                text: root.row.label
            }

            StyledSwitch {
                id: toggle

                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                checked: root.value === true
                onToggled: root.changed(checked)
            }
        }
    }

    Component {
        id: sliderRow

        Column {
            id: slide

            readonly property real from: root.row.from
            readonly property real to: root.row.to
            readonly property real step: root.row.step ?? 0

            function snap(position: real): real {
                const raw = from + position * (to - from);
                return step > 0 ? Math.round((raw - from) / step) * step + from : Math.round(raw * 100) / 100;
            }

            spacing: Tokens.spacing.small

            Item {
                width: parent.width
                height: title.implicitHeight

                StyledText {
                    id: title

                    text: root.row.label
                }

                StyledText {
                    anchors.right: parent.right
                    text: root.row.percent ? `${Math.round(root.value * 100)}%` : String(Math.round(root.value * 100) / 100)
                    color: Colours.palette.m3onSurfaceVariant
                }
            }

            StyledSlider {
                implicitWidth: slide.width
                implicitHeight: 12
                value: (Number(root.value) - slide.from) / (slide.to - slide.from)
                onInteraction: v => {
                    const next = slide.snap(v);
                    if (next !== root.value)
                        root.changed(next);
                }
            }
        }
    }

    Component {
        id: colourRow

        ColourSetting {
            label: root.row.label
            value: String(root.value)
            onPicked: v => root.changed(v)
        }
    }

    Component {
        id: fontRow

        FontSetting {
            label: root.row.label
            value: String(root.value)
            onPicked: v => root.changed(v)
        }
    }

    Component {
        id: textRow

        Column {
            spacing: Tokens.spacing.small

            StyledText {
                text: root.row.label
            }

            StyledRect {
                width: parent.width
                height: Math.min(140, field.implicitHeight + Tokens.padding.small * 2)
                radius: Tokens.rounding.small
                color: Colours.palette.m3surfaceContainerHighest
                border.width: field.activeFocus ? 2 : 0
                border.color: Colours.palette.m3primary
                clip: true

                TextEdit {
                    id: field

                    anchors.fill: parent
                    anchors.margins: Tokens.padding.small
                    wrapMode: TextEdit.Wrap
                    selectByMouse: true
                    color: Colours.palette.m3onSurface
                    selectionColor: Colours.palette.m3primary
                    selectedTextColor: Colours.palette.m3onPrimary
                    font: Tokens.font.body.medium
                    text: String(root.value)
                    onTextChanged: {
                        if (activeFocus && text !== root.value)
                            root.changed(text);
                    }
                    // A line of its own only where the row asks for lines.
                    Keys.onReturnPressed: event => {
                        if (root.row.multiline)
                            event.accepted = false;
                        else
                            focus = false;
                    }

                    StyledText {
                        visible: !field.text
                        text: root.row.placeholder ?? ""
                        color: Colours.palette.m3outline
                    }
                }
            }
        }
    }

    Component {
        id: fileRow

        Column {
            spacing: Tokens.spacing.small

            Item {
                width: parent.width
                height: 32

                StyledText {
                    anchors.verticalCenter: parent.verticalCenter
                    text: root.row.label
                }

                Chip {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    icon: "folder_open"
                    label: "Choose"
                    onClicked: {
                        WidgetStore.choosing = true;
                        dialog.open();
                    }
                }
            }

            StyledText {
                width: parent.width
                visible: String(root.value) !== ""
                elide: Text.ElideMiddle
                text: String(root.value)
                color: Colours.palette.m3onSurfaceVariant
            }

            FileDialog {
                id: dialog

                title: "Choose a picture"
                filterLabel: "Images"
                filters: ["png", "jpg", "jpeg", "gif", "webp", "bmp"]
                onAccepted: path => {
                    WidgetStore.choosing = false;
                    root.changed(path);
                }
                onRejected: WidgetStore.choosing = false
            }
        }
    }
}
