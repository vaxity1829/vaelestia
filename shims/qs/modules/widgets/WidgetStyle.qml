pragma Singleton

// Colours and fonts as the widgets name them. A colour is a role of the shell's
// scheme ("primary"), so it follows the wallpaper, or one of its own
// ("#aarrggbb"). No font is the theme's.
import QtQuick
import Quickshell
import Caelestia.Config
import qs.services

Singleton {
    id: root

    readonly property list<string> roles: ["primary", "secondary", "tertiary", "onSurface", "onSurfaceVariant", "outline", "surface", "surfaceContainer", "surfaceContainerHighest", "primaryContainer", "secondaryContainer", "onPrimary"]
    readonly property string sans: Tokens.font.body.medium.family
    readonly property string clockFace: Tokens.font.clock.size(12).build().family
    readonly property var families: Qt.fontFamilies().filter(f => !f.startsWith("@"))

    function colour(value: var): color {
        const name = String(value ?? "");
        if (name.startsWith("#"))
            return name;
        if (name === "white")
            return "#ffffff";
        if (name === "black")
            return "#000000";
        return Colours.palette[`m3${name}`] ?? Colours.palette.m3onSurface;
    }

    function family(chosen: var, fallback: string): string {
        return chosen && families.includes(chosen) ? chosen : fallback;
    }
}
