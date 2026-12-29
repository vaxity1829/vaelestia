pragma ComponentBehavior: Bound

// Windows copy of qml/modules/nexus/pages/wallandstyle/ColourSelect.qml, which
// is unfinished upstream: picks a colour scheme, its mode and its style.
import QtQuick
import QtQuick.Layouts
import Quickshell
import Quickshell.Io
import Caelestia.Config
import Caelestia.I18n
import qs.components
import qs.components.controls
import qs.services
import qs.modules.nexus.common

PageBase {
    id: root

    property var schemes: []
    property string current
    property string mode: "dark"
    property string variant: "tonalspot"

    function title_(word: string): string {
        return word.charAt(0).toUpperCase() + word.slice(1);
    }

    function apply(args: list<string>): void {
        setter.command = ["caelestia", "scheme", "set"].concat(args);
        setter.running = true;
    }

    // PageBase takes only visual children, so the helpers are properties.
    title: Tr.tr("Colours")
    isSubPage: true

    readonly property Process lister: Process {
        running: true
        command: ["caelestia", "scheme", "list"]
        stdout: StdioCollector {
            onStreamFinished: {
                const found = [];
                for (const [name, flavours] of Object.entries(JSON.parse(text)))
                    for (const [flavour, colours] of Object.entries(flavours))
                        found.push({
                            name,
                            flavour,
                            primary: String(colours.primary).replace("#", "")
                        });
                // The wallpaper's own colours first.
                found.sort((a, b) => (b.name === "dynamic") - (a.name === "dynamic") || `${a.name} ${a.flavour}`.localeCompare(`${b.name} ${b.flavour}`));
                root.schemes = found;
            }
        }
    }

    readonly property Process reading: Process {
        id: getter

        running: true
        command: ["caelestia", "scheme", "get", "-nfmv"]
        stdout: StdioCollector {
            onStreamFinished: {
                const [name, flavour, mode, variant] = text.trim().split("\n").map(l => l.trim());
                root.current = `${name} ${flavour}`;
                root.mode = mode;
                root.variant = variant;
            }
        }
    }

    readonly property Process writing: Process {
        id: setter

        stdout: StdioCollector {
            onStreamFinished: getter.running = true
        }
    }

    readonly property Variants styles: Variants {
        id: variants

        model: [
            {
                id: "tonalspot",
                label: Tr.trCtx("Tonal Spot", "M3 scheme variant name")
            },
            {
                id: "vibrant",
                label: Tr.trCtx("Vibrant", "M3 scheme variant name")
            },
            {
                id: "expressive",
                label: Tr.trCtx("Expressive", "M3 scheme variant name")
            },
            {
                id: "fidelity",
                label: Tr.trCtx("Fidelity", "M3 scheme variant name")
            },
            {
                id: "content",
                label: Tr.trCtx("Content", "M3 scheme variant name")
            },
            {
                id: "fruitsalad",
                label: Tr.trCtx("Fruit Salad", "M3 scheme variant name")
            },
            {
                id: "rainbow",
                label: Tr.trCtx("Rainbow", "M3 scheme variant name")
            },
            {
                id: "neutral",
                label: Tr.trCtx("Neutral", "M3 scheme variant name")
            },
            {
                id: "monochrome",
                label: Tr.trCtx("Monochrome", "M3 scheme variant name")
            }
        ]

        MenuItem {
            required property var modelData

            text: modelData.label
        }
    }

    ColumnLayout {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        width: root.cappedWidth
        spacing: Tokens.spacing.extraSmall / 2

        ToggleRow {
            first: true
            text: Tr.tr("Light mode")
            checked: root.mode === "light"
            onToggled: root.apply(["-m", checked ? "light" : "dark"])
        }

        SelectRow {
            last: true
            label: Tr.tr("Style")
            menuItems: variants.instances
            active: variants.instances.find(i => i.modelData.id === root.variant) ?? null
            onSelected: item => root.apply(["-v", item.modelData.id])
        }

        SectionHeader {
            text: Tr.tr("Colour scheme")
        }

        Repeater {
            model: root.schemes

            RowButton {
                id: row

                required property var modelData
                required property int index

                first: index === 0
                last: index === root.schemes.length - 1
                icon: "palette"
                iconLabel.color: `#${modelData.primary}`
                text: modelData.name === "dynamic" ? Tr.tr("From the wallpaper") : `${root.title_(modelData.name)} ${modelData.flavour === "default" ? "" : modelData.flavour}`.trim()
                trailingIcon: root.current === `${modelData.name} ${modelData.flavour}` ? "check" : ""
                onClicked: root.apply(["-n", row.modelData.name, "-f", row.modelData.flavour])
            }
        }
    }
}
