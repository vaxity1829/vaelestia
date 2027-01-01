pragma Singleton

// Windows copy of qml/modules/nexus/PageRegistry.qml: without the unfinished Plugins page, and
// with pages of its own for Windows, the mini taskbar and updates.
import QtQuick
import Caelestia.I18n

QtObject {
    id: root

    readonly property list<var> pages: [
        // Appearance
        {
            label: Tr.tr("Wallpaper & style"),
            icon: "palette",
            description: Tr.tr("Wallpaper, fonts, colours"),
            category: "appearance"
        },

        // Connectivity
        // TODO
        // {
        //     label: Tr.tr("Display"),
        //     icon: "monitor",
        //     description: Tr.tr("Output configuration"),
        //     category: "connectivity"
        // },
        {
            label: Tr.tr("Network"),
            icon: "wifi",
            description: Tr.tr("Wi-Fi, ethernet"),
            category: "connectivity"
        },
        {
            label: Tr.tr("Connected devices"),
            icon: "devices_other",
            description: Tr.tr("Bluetooth, pairing"),
            category: "connectivity",
            noFill: true
        },
        {
            label: Tr.tr("Audio"),
            icon: "volume_up",
            description: Tr.tr("App volumes, sound devices"),
            category: "connectivity"
        },

        // Shell
        {
            label: Tr.tr("Windows"),
            icon: "grid_view",
            description: Tr.tr("Tiling, shortcuts, replacing Explorer"),
            category: "shell"
        },
        {
            label: Tr.tr("Mini taskbar"),
            icon: "bottom_app_bar",
            description: Tr.tr("Magnify, always visible, sizes"),
            category: "shell"
        },
        {
            label: Tr.tr("Panels"),
            icon: "dock_to_bottom",
            description: Tr.tr("Dashboard, taskbar, launcher, sidebar"),
            category: "shell"
        },
        {
            label: Tr.tr("Apps"),
            icon: "apps",
            description: Tr.tr("Default apps, favourites, hidden apps"),
            category: "shell"
        },
        {
            label: Tr.tr("Services"),
            icon: "build",
            description: Tr.tr("Poll intervals, lyrics backend"),
            category: "shell"
        },
        {
            label: Tr.tr("Language & region"),
            icon: "globe",
            description: Tr.tr("UI language, weather location, display units"),
            category: "shell"
        },
        {
            label: Tr.tr("Experiments"),
            icon: "science",
            description: Tr.tr("Rust Edition"),
            category: "shell"
        },

        // About
        {
            label: Tr.tr("Updates"),
            icon: "update",
            description: Tr.tr("New versions of Vaelestia"),
            category: "about"
        },
        {
            label: Tr.tr("About"),
            icon: "info",
            description: Tr.tr("System information, credits, reset"),
            category: "about"
        },
    ]
}
