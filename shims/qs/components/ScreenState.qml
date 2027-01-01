import Quickshell

PersistentProperties {
    required property ShellScreen modelData

    // Drawer visibilities
    property bool bar
    property bool osd
    property bool session
    property bool launcher
    property bool dashboard
    property bool utilities
    property bool sidebar
    // Windows port: what the launcher is to open with.
    property string launcherQuery
    // Windows port: how often the mini taskbar has come up, and how often it
    // has been asked to, for the guide. Numbers, so that no drawer call sees them.
    property int dockShows
    property int dockAsk

    // Dashboard state
    property int dashboardTab
    property date dashboardDate: new Date()
}
