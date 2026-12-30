pragma Singleton

// Each kind of widget: its name, how it comes, and the settings it offers. The
// editor builds itself from `schema`; a row with `when` shows only while that
// setting has one of the values.
import QtQuick
import Quickshell

Singleton {
    id: root

    readonly property list<string> order: ["clock", "lyrics", "media", "weather", "system", "calendar", "visualiser", "text", "photo"]

    readonly property var common: ({
            background: "none",
            bgColour: "surfaceContainer",
            bgOpacity: 0.85,
            outlineColour: "primary",
            radius: 28,
            padding: 16,
            shadow: true,
            font: "",
            weight: 500,
            italic: false,
            textColour: "onSurface",
            accentColour: "primary"
        })

    // Rows every widget has.
    readonly property var cardSchema: [
        {
            section: "Background"
        },
        {
            key: "background",
            label: "Style",
            kind: "choice",
            options: [["none", "None"], ["card", "Card"], ["outline", "Outline"]]
        },
        {
            key: "bgColour",
            label: "Colour",
            kind: "colour",
            when: ["background", ["card"]]
        },
        {
            key: "outlineColour",
            label: "Colour",
            kind: "colour",
            when: ["background", ["outline"]]
        },
        {
            key: "bgOpacity",
            label: "Opacity",
            kind: "slider",
            from: 0,
            to: 1,
            percent: true,
            when: ["background", ["card", "outline"]]
        },
        {
            key: "radius",
            label: "Corners",
            kind: "slider",
            from: 0,
            to: 80,
            step: 1
        },
        {
            key: "padding",
            label: "Padding",
            kind: "slider",
            from: 0,
            to: 60,
            step: 1
        },
        {
            key: "shadow",
            label: "Shadow",
            kind: "toggle"
        }
    ]

    readonly property var fontSchema: [
        {
            section: "Font"
        },
        {
            key: "font",
            label: "Typeface",
            kind: "font"
        },
        {
            key: "weight",
            label: "Weight",
            kind: "slider",
            from: 100,
            to: 900,
            step: 100
        },
        {
            key: "italic",
            label: "Italic",
            kind: "toggle"
        }
    ]

    readonly property var types: ({
            clock: {
                name: "Clock",
                icon: "schedule",
                defaults: {
                    style: "stacked",
                    hours: "system",
                    seconds: false,
                    date: true,
                    dateFormat: "dddd d",
                    customFormat: "",
                    align: "center",
                    weight: 700,
                    hourColour: "primary",
                    textColour: "onSurface",
                    dateColour: "onSurfaceVariant",
                    padding: 8
                },
                schema: [
                    {
                        section: "Clock"
                    },
                    {
                        key: "style",
                        label: "Layout",
                        kind: "choice",
                        options: [["stacked", "Stacked"], ["inline", "In a line"], ["column", "Caelestia"]]
                    },
                    {
                        key: "hours",
                        label: "Hours",
                        kind: "choice",
                        options: [["system", "As Windows"], ["12", "12"], ["24", "24"]]
                    },
                    {
                        key: "seconds",
                        label: "Seconds",
                        kind: "toggle"
                    },
                    {
                        key: "align",
                        label: "Alignment",
                        kind: "choice",
                        options: [["left", "Left"], ["center", "Centre"], ["right", "Right"]],
                        when: ["style", ["stacked", "inline"]]
                    },
                    {
                        key: "date",
                        label: "Date",
                        kind: "toggle",
                        when: ["style", ["stacked", "inline"]]
                    },
                    {
                        key: "dateFormat",
                        label: "Date as",
                        kind: "choice",
                        options: [["dddd d", "Monday 30"], ["ddd, d MMM", "Mon, 30 Dec"], ["d MMMM yyyy", "30 December 2026"], ["dd/MM/yyyy", "30/12/2026"], ["custom", "Custom"]],
                        when: ["style", ["stacked", "inline"]]
                    },
                    {
                        key: "customFormat",
                        label: "Custom date",
                        kind: "text",
                        placeholder: "dddd, d MMMM",
                        when: ["dateFormat", ["custom"]]
                    },
                    {
                        section: "Colours"
                    },
                    {
                        key: "hourColour",
                        label: "Hours",
                        kind: "colour"
                    },
                    {
                        key: "textColour",
                        label: "Minutes",
                        kind: "colour"
                    },
                    {
                        key: "dateColour",
                        label: "Date",
                        kind: "colour"
                    }
                ]
            },
            lyrics: {
                name: "Lyrics",
                icon: "lyrics",
                defaults: {
                    font: "Ink Free",
                    weight: 600,
                    fontSize: 22,
                    lines: 5,
                    width: 420,
                    spacing: 8,
                    align: "left",
                    textColour: "onSurface",
                    otherColour: "onSurface",
                    otherOpacity: 0.45,
                    sweep: true,
                    hideEmpty: true,
                    timing: 0
                },
                schema: [
                    {
                        section: "Lyrics"
                    },
                    {
                        key: "fontSize",
                        label: "Text size",
                        kind: "slider",
                        from: 12,
                        to: 56,
                        step: 1
                    },
                    {
                        key: "lines",
                        label: "Lines",
                        kind: "slider",
                        from: 1,
                        to: 11,
                        step: 2
                    },
                    {
                        key: "width",
                        label: "Width",
                        kind: "slider",
                        from: 200,
                        to: 900,
                        step: 10
                    },
                    {
                        key: "spacing",
                        label: "Line spacing",
                        kind: "slider",
                        from: 0,
                        to: 30,
                        step: 1
                    },
                    {
                        key: "align",
                        label: "Alignment",
                        kind: "choice",
                        options: [["left", "Left"], ["center", "Centre"], ["right", "Right"]]
                    },
                    {
                        key: "sweep",
                        label: "Light up words as they are sung",
                        kind: "toggle"
                    },
                    {
                        key: "timing",
                        label: "Words later by (seconds)",
                        kind: "slider",
                        from: -3,
                        to: 3,
                        step: 0.1
                    },
                    {
                        key: "hideEmpty",
                        label: "Hide without lyrics",
                        kind: "toggle"
                    },
                    {
                        section: "Colours"
                    },
                    {
                        key: "textColour",
                        label: "Current line",
                        kind: "colour"
                    },
                    {
                        key: "otherColour",
                        label: "Other lines",
                        kind: "colour"
                    },
                    {
                        key: "otherOpacity",
                        label: "Others' opacity",
                        kind: "slider",
                        from: 0.05,
                        to: 1,
                        percent: true
                    }
                ]
            },
            media: {
                name: "Now playing",
                icon: "music_note",
                defaults: {
                    layout: "card",
                    art: "rounded",
                    progress: true,
                    controls: true,
                    extras: true,
                    artist: true,
                    width: 240,
                    hideIdle: true,
                    background: "card",
                    padding: 14,
                    radius: 24,
                    weight: 600,
                    accentColour: "primary"
                },
                schema: [
                    {
                        section: "Now playing"
                    },
                    {
                        key: "layout",
                        label: "Layout",
                        kind: "choice",
                        options: [["card", "Tall"], ["row", "Wide"]]
                    },
                    {
                        key: "width",
                        label: "Width",
                        kind: "slider",
                        from: 160,
                        to: 640,
                        step: 10
                    },
                    {
                        key: "art",
                        label: "Cover",
                        kind: "choice",
                        options: [["rounded", "Rounded"], ["circle", "Round"], ["square", "Square"], ["none", "None"]]
                    },
                    {
                        key: "artist",
                        label: "Artist",
                        kind: "toggle"
                    },
                    {
                        key: "progress",
                        label: "Progress",
                        kind: "toggle"
                    },
                    {
                        key: "controls",
                        label: "Buttons",
                        kind: "toggle"
                    },
                    {
                        key: "extras",
                        label: "Shuffle and repeat",
                        kind: "toggle",
                        when: ["controls", [true]]
                    },
                    {
                        key: "hideIdle",
                        label: "Hide when nothing plays",
                        kind: "toggle"
                    },
                    {
                        section: "Colours"
                    },
                    {
                        key: "textColour",
                        label: "Text",
                        kind: "colour"
                    },
                    {
                        key: "accentColour",
                        label: "Accent",
                        kind: "colour"
                    }
                ]
            },
            weather: {
                name: "Weather",
                icon: "partly_cloudy_day",
                defaults: {
                    days: 4,
                    city: true,
                    details: true,
                    width: 300,
                    background: "card",
                    padding: 18,
                    weight: 600
                },
                schema: [
                    {
                        section: "Weather"
                    },
                    {
                        key: "width",
                        label: "Width",
                        kind: "slider",
                        from: 220,
                        to: 560,
                        step: 10
                    },
                    {
                        key: "city",
                        label: "Place",
                        kind: "toggle"
                    },
                    {
                        key: "details",
                        label: "Feels like and humidity",
                        kind: "toggle"
                    },
                    {
                        key: "days",
                        label: "Days ahead",
                        kind: "slider",
                        from: 0,
                        to: 6,
                        step: 1
                    },
                    {
                        section: "Colours"
                    },
                    {
                        key: "textColour",
                        label: "Text",
                        kind: "colour"
                    },
                    {
                        key: "accentColour",
                        label: "Accent",
                        kind: "colour"
                    }
                ]
            },
            system: {
                name: "System",
                icon: "monitoring",
                defaults: {
                    cpu: true,
                    memory: true,
                    gpu: true,
                    disk: false,
                    network: false,
                    style: "rings",
                    background: "card",
                    padding: 18,
                    weight: 600
                },
                schema: [
                    {
                        section: "Shows"
                    },
                    {
                        key: "style",
                        label: "Layout",
                        kind: "choice",
                        options: [["rings", "Rings"], ["bars", "Bars"]]
                    },
                    {
                        key: "cpu",
                        label: "Processor",
                        kind: "toggle"
                    },
                    {
                        key: "memory",
                        label: "Memory",
                        kind: "toggle"
                    },
                    {
                        key: "gpu",
                        label: "Graphics",
                        kind: "toggle"
                    },
                    {
                        key: "disk",
                        label: "Disks",
                        kind: "toggle"
                    },
                    {
                        key: "network",
                        label: "Network speed",
                        kind: "toggle"
                    },
                    {
                        section: "Colours"
                    },
                    {
                        key: "textColour",
                        label: "Text",
                        kind: "colour"
                    },
                    {
                        key: "accentColour",
                        label: "Accent",
                        kind: "colour"
                    }
                ]
            },
            calendar: {
                name: "Calendar",
                icon: "calendar_month",
                defaults: {
                    monday: true,
                    heading: true,
                    cell: 36,
                    background: "card",
                    padding: 16
                },
                schema: [
                    {
                        section: "Calendar"
                    },
                    {
                        key: "cell",
                        label: "Day size",
                        kind: "slider",
                        from: 24,
                        to: 72,
                        step: 1
                    },
                    {
                        key: "monday",
                        label: "Week starts Monday",
                        kind: "toggle"
                    },
                    {
                        key: "heading",
                        label: "Month heading",
                        kind: "toggle"
                    },
                    {
                        section: "Colours"
                    },
                    {
                        key: "textColour",
                        label: "Days",
                        kind: "colour"
                    },
                    {
                        key: "accentColour",
                        label: "Today",
                        kind: "colour"
                    }
                ]
            },
            visualiser: {
                name: "Visualiser",
                icon: "graphic_eq",
                defaults: {
                    bars: 32,
                    width: 420,
                    height: 120,
                    gap: 4,
                    mirror: false,
                    accentColour: "primary",
                    padding: 8,
                    radius: 20
                },
                noFont: true,
                schema: [
                    {
                        section: "Bars"
                    },
                    {
                        key: "width",
                        label: "Width",
                        kind: "slider",
                        from: 160,
                        to: 1600,
                        step: 10
                    },
                    {
                        key: "height",
                        label: "Height",
                        kind: "slider",
                        from: 40,
                        to: 500,
                        step: 10
                    },
                    {
                        key: "bars",
                        label: "How many",
                        kind: "slider",
                        from: 8,
                        to: 64,
                        step: 1
                    },
                    {
                        key: "gap",
                        label: "Gap",
                        kind: "slider",
                        from: 0,
                        to: 20,
                        step: 1
                    },
                    {
                        key: "mirror",
                        label: "Grow both ways",
                        kind: "toggle"
                    },
                    {
                        key: "accentColour",
                        label: "Colour",
                        kind: "colour"
                    }
                ]
            },
            text: {
                name: "Text",
                icon: "text_fields",
                defaults: {
                    text: "Hello",
                    fontSize: 36,
                    align: "center",
                    width: 420
                },
                schema: [
                    {
                        section: "Text"
                    },
                    {
                        key: "text",
                        label: "Words",
                        kind: "text",
                        multiline: true,
                        placeholder: "Write something"
                    },
                    {
                        key: "fontSize",
                        label: "Text size",
                        kind: "slider",
                        from: 10,
                        to: 160,
                        step: 1
                    },
                    {
                        key: "width",
                        label: "Widest",
                        kind: "slider",
                        from: 120,
                        to: 1200,
                        step: 10
                    },
                    {
                        key: "align",
                        label: "Alignment",
                        kind: "choice",
                        options: [["left", "Left"], ["center", "Centre"], ["right", "Right"]]
                    },
                    {
                        key: "textColour",
                        label: "Colour",
                        kind: "colour"
                    }
                ]
            },
            photo: {
                name: "Picture",
                icon: "image",
                defaults: {
                    path: "",
                    shape: "rounded",
                    width: 320,
                    ratio: "own",
                    padding: 0,
                    radius: 24
                },
                noFont: true,
                schema: [
                    {
                        section: "Picture"
                    },
                    {
                        key: "path",
                        label: "File",
                        kind: "file"
                    },
                    {
                        key: "width",
                        label: "Width",
                        kind: "slider",
                        from: 80,
                        to: 1400,
                        step: 10
                    },
                    {
                        key: "ratio",
                        label: "Shape",
                        kind: "choice",
                        options: [["own", "Its own"], ["1", "Square"], ["1.5", "Wide"], ["0.6667", "Tall"]]
                    },
                    {
                        key: "shape",
                        label: "Corners",
                        kind: "choice",
                        options: [["rounded", "Rounded"], ["circle", "Round"], ["square", "Square"]]
                    }
                ]
            }
        })

    function config(type: string, settings: var): var {
        return Object.assign({}, common, types[type]?.defaults ?? {}, settings ?? {});
    }

    function schema(type: string): var {
        const t = types[type];
        if (!t)
            return [];
        return t.schema.concat(t.noFont ? [] : fontSchema, cardSchema);
    }
}
