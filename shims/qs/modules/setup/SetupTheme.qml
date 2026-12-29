import QtQuick

// The shell's colours when it has run here before, Caelestia's own otherwise.
QtObject {
    readonly property var colours: setup.colours

    readonly property color m3surface: colours.surface ?? "#191114"
    readonly property color m3surfaceContainer: colours.surfaceContainer ?? "#261d20"
    readonly property color m3surfaceContainerHigh: colours.surfaceContainerHigh ?? "#31282a"
    readonly property color m3surfaceContainerHighest: colours.surfaceContainerHighest ?? "#3c3235"
    readonly property color m3onSurface: colours.onSurface ?? "#efdfe2"
    readonly property color m3onSurfaceVariant: colours.onSurfaceVariant ?? "#d5c2c6"
    readonly property color m3outline: colours.outline ?? "#9e8c91"
    readonly property color m3outlineVariant: colours.outlineVariant ?? "#514347"
    readonly property color m3primary: colours.primary ?? "#ffb0ca"
    readonly property color m3onPrimary: colours.onPrimary ?? "#541d34"
    readonly property color m3primaryContainer: colours.primaryContainer ?? "#6f334a"
    readonly property color m3onPrimaryContainer: colours.onPrimaryContainer ?? "#ffd9e3"
    readonly property color m3secondaryContainer: colours.secondaryContainer ?? "#5a3f48"
    readonly property color m3onSecondaryContainer: colours.onSecondaryContainer ?? "#ffd9e3"
    readonly property color m3error: colours.error ?? "#ffb4ab"
    readonly property color m3errorContainer: colours.errorContainer ?? "#93000a"
    readonly property color m3onErrorContainer: colours.onErrorContainer ?? "#ffdad6"
}
