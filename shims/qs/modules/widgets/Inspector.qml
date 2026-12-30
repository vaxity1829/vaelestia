pragma ComponentBehavior: Bound

import QtQuick
import Caelestia.Config
import qs.components
import qs.components.controls
import qs.services
import qs.modules.widgets

// The selected widget's settings, in the floating panel.
FloatingPanel {
    id: root

    required property string uid
    readonly property var entry: WidgetStore.entry(uid)
    readonly property string type: entry?.type ?? ""
    readonly property var cfg: entry ? WidgetCatalog.config(type, entry.settings) : ({})
    readonly property var info: WidgetCatalog.types[type] ?? null
    // The grids on this screen it could lie on.
    readonly property var grids: WidgetStore.guidesOn(screenName)
    property string screenName
    property var frame: null

    // Ways to stretch it, as corners' offsets.
    readonly property var presets: [
        {
            name: "Flat",
            corners: null
        },
        {
            name: "Tilt left",
            corners: [[0, -0.11], [0, 0.03], [0, -0.03], [0, 0.11]]
        },
        {
            name: "Tilt right",
            corners: [[0, 0.03], [0, -0.11], [0, 0.11], [0, -0.03]]
        },
        {
            name: "Lean back",
            corners: [[0.09, 0], [-0.09, 0], [0.04, 0], [-0.04, 0]]
        }
    ]

    function isShaped(corners: var): bool {
        return !entry?.stick && JSON.stringify(entry?.corners ?? null) === JSON.stringify(corners);
    }

    function reshape(corners: var): void {
        entry.stick = null;
        entry.corners = corners;
    }

    // A new grid on the plane its corners make, to line others up on.
    function gridFromShape(): void {
        const q = frame.quad.map(p => [p[0] + frame.x, p[1] + frame.y]);
        const m = Quad.unitToQuad(q);
        // Three widgets each way, or less where the horizon is near.
        for (const reach of [1, 0.5, 0]) {
            const points = [[-reach, -reach], [1 + reach, -reach], [1 + reach, 1 + reach], [-reach, 1 + reach]].map(at => Quad.apply(m, at[0], at[1]));
            if (points.some(p => p[2] < 0.2))
                continue;
            WidgetStore.guide = WidgetStore.addGuide("flat", screenName, points.map(p => [p[0] / areaWidth, p[1] / areaHeight]));
            return;
        }
    }

    icon: info?.icon ?? ""
    title: info?.name ?? ""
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

            SettingControl {
                width: parent.width
                row: ({
                        key: "size",
                        label: "Size",
                        kind: "slider",
                        from: 0.3,
                        to: 4,
                        percent: true
                    })
                value: root.entry?.size ?? 1
                onChanged: v => {
                    if (root.entry)
                        root.entry.size = v;
                }
            }

            StyledText {
                text: "Shape"
                color: Colours.palette.m3primary
                font: Tokens.font.label.medium
                topPadding: Tokens.padding.small
            }

            Flow {
                width: parent.width
                spacing: 6

                Chip {
                    icon: "transform"
                    label: "Free transform"
                    active: WidgetStore.freeTransform
                    onClicked: WidgetStore.toggleFree()
                }

                Repeater {
                    model: root.presets

                    Chip {
                        required property var modelData

                        label: modelData.name
                        active: root.isShaped(modelData.corners)
                        onClicked: root.reshape(modelData.corners)
                    }
                }
            }

            // Lying flat on a perspective grid.
            StyledText {
                text: "Lie flat on"
                color: Colours.palette.m3primary
                font: Tokens.font.label.medium
                topPadding: Tokens.padding.small
            }

            Flow {
                width: parent.width
                spacing: 6

                Repeater {
                    model: root.grids

                    Chip {
                        required property var modelData

                        icon: "view_in_ar"
                        label: WidgetStore.guideTitle(modelData.uid)
                        active: root.entry?.stick?.guide === modelData.uid
                        onClicked: {
                            if (active)
                                root.frame.unlay();
                            else
                                root.frame.lay(modelData.uid, 0.5, 0.5, true);
                        }
                    }
                }

                Chip {
                    visible: root.grids.length === 0
                    icon: "add"
                    label: "New floor grid"
                    onClicked: {
                        const uid = WidgetStore.addGuide("floor", root.screenName, null);
                        root.frame.lay(uid, 0.5, 0.5, true);
                    }
                }

                Chip {
                    visible: WidgetStore.isShaped(root.entry?.corners ?? null) && !root.entry?.stick
                    icon: "add_box"
                    label: "Grid from this shape"
                    onClicked: root.gridFromShape()
                }
            }

            SettingControl {
                width: parent.width
                visible: !!root.entry?.stick
                row: ({
                        key: "turn",
                        label: "Turn where it lies (degrees)",
                        kind: "slider",
                        from: -180,
                        to: 180,
                        step: 1
                    })
                value: root.entry?.stick?.turn ?? 0
                onChanged: v => root.frame?.turnOnPlane(v)
            }

            Repeater {
                model: WidgetCatalog.schema(root.type)

                SettingControl {
                    required property var modelData

                    width: all.width
                    visible: !modelData.when || modelData.when[1].includes(root.cfg[modelData.when[0]])
                    row: modelData
                    value: modelData.key ? root.cfg[modelData.key] : null
                    onChanged: v => WidgetStore.set(root.uid, modelData.key, v)
                }
            }

            StyledText {
                text: "Widget"
                color: Colours.palette.m3primary
                font: Tokens.font.label.medium
                topPadding: Tokens.padding.medium
            }

            Flow {
                width: parent.width
                spacing: 6

                Chip {
                    icon: "visibility_off"
                    label: "Turn off"
                    onClicked: WidgetStore.setOff(root.uid, true)
                }

                Chip {
                    icon: "align_horizontal_center"
                    label: "Centre across"
                    onClicked: {
                        const f = root.frame;
                        if (f.entry.stick && f.lieAt(f.areaWidth / 2, f.entry.cy * f.areaHeight, false))
                            return;
                        f.comeOff();
                        f.entry.cx = 0.5;
                    }
                }

                Chip {
                    icon: "align_vertical_center"
                    label: "Centre down"
                    onClicked: {
                        const f = root.frame;
                        if (f.entry.stick && f.lieAt(f.entry.cx * f.areaWidth, f.areaHeight / 2, false))
                            return;
                        f.comeOff();
                        f.entry.cy = 0.5;
                    }
                }

                Chip {
                    icon: "content_copy"
                    label: "Duplicate"
                    onClicked: WidgetStore.selected = WidgetStore.duplicate(root.uid)
                }

                Chip {
                    icon: "flip_to_front"
                    label: "To front"
                    onClicked: WidgetStore.raise(root.uid)
                }

                Chip {
                    icon: "flip_to_back"
                    label: "To back"
                    onClicked: WidgetStore.lower(root.uid)
                }

                Chip {
                    icon: root.entry?.locked ? "lock" : "lock_open"
                    label: root.entry?.locked ? "Locked" : "Lock"
                    active: root.entry?.locked ?? false
                    onClicked: root.entry.locked = !root.entry.locked
                }

                Chip {
                    visible: !!root.entry?.span && !root.entry?.locked
                    icon: "fit_screen"
                    label: "Own width and height"
                    onClicked: root.frame.unspan()
                }

                Chip {
                    icon: "restart_alt"
                    label: "Reset"
                    onClicked: WidgetStore.resetSettings(root.uid)
                }

                Chip {
                    icon: "delete"
                    label: "Remove"
                    danger: true
                    onClicked: WidgetStore.remove(root.uid)
                }
            }
        }
    }
}
