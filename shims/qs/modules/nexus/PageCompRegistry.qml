pragma Singleton

// Windows copy of qml/modules/nexus/PageCompRegistry.qml: matching PageRegistry.
import QtQuick
import QtQuick.Layouts
import Caelestia.Config
import Caelestia.I18n
import qs.components
import qs.services
import qs.modules.nexus.common
import qs.modules.nexus.pages
import qs.modules.nexus.pages.apps
import qs.modules.nexus.pages.audio
import qs.modules.nexus.pages.bluetooth
import qs.modules.nexus.pages.network
import qs.modules.nexus.pages.panels
import qs.modules.nexus.pages.services
import qs.modules.nexus.pages.wallandstyle
import qs.modules.nexus.pages.panels.taskbar

QtObject {
    id: root

    readonly property list<Component> pageComps: [
        // Appearance
        Component {
            // Wallpaper & style
            StackPage {
                Component {
                    WallpaperAndStyle {
                        resetGroup: "wallpaper"
                    }
                }
                Component {
                    WallpaperSelect {}
                }
                Component {
                    WallpaperCategory {}
                }
                Component {
                    ColourSelect {}
                }
            }
        },

        // Connectivity
        Component {
            // Network
            StackPage {
                Component {
                    NetworkPage {
                        resetGroup: "network"
                    }
                }
                Component {
                    EthernetDetailPage {}
                }
                Component {
                    AddNetworkPage {}
                }
                Component {
                    NetworkDetailPage {}
                }
                Component {
                    AddVpnPage {}
                }
                Component {
                    AllNetworksPage {}
                }
                Component {
                    SavedNetworksPage {}
                }
            }
        },
        Component {
            // Bluetooth
            StackPage {
                Component {
                    BluetoothPage {}
                }
                Component {
                    BtDeviceInfo {}
                }
                Component {
                    BluetoothPairing {}
                }
            }
        },
        Component {
            // Audio
            StackPage {
                Component {
                    AudioPage {}
                }
                Component {
                    AppVolumes {}
                }
            }
        },

        // Shell
        Component {
            // Windows
            StackPage {
                Component {
                    WindowsPage {
                        resetGroup: "windows"
                    }
                }
            }
        },
        Component {
            // Mini taskbar
            StackPage {
                Component {
                    MiniTaskbarPage {
                        resetGroup: "dock"
                    }
                }
            }
        },
        Component {
            // Panels
            StackPage {
                Component {
                    PanelsPage {
                        resetGroup: "panels"
                    }
                }
                Component {
                    DashboardPanel {
                        resetGroup: "dashboard"
                    }
                }
                Component {
                    TaskbarPanel {
                        resetGroup: "taskbar"
                    }
                }
                Component {
                    LauncherPanel {
                        resetGroup: "launcher"
                    }
                }
                Component {
                    SidebarPanel {
                        resetGroup: "sidebar"
                    }
                }
                Component {
                    UtilitiesPanel {
                        resetGroup: "utilities"
                    }
                }

                // Taskbar component sub-pages
                Component {
                    BarWorkspaces {
                        resetGroup: "barWorkspaces"
                    }
                }
                Component {
                    BarActiveWindow {
                        resetGroup: "barActiveWindow"
                    }
                }
                Component {
                    BarTray {
                        resetGroup: "barTray"
                    }
                }
                Component {
                    BarStatusIcons {
                        resetGroup: "barStatusIcons"
                    }
                }
                Component {
                    BarClock {
                        resetGroup: "barClock"
                    }
                }
            }
        },
        Component {
            // Apps
            StackPage {
                Component {
                    AppsPage {
                        resetGroup: "apps"
                    }
                }
                Component {
                    AllApps {}
                }
                Component {
                    AppInfo {}
                }
            }
        },
        Component {
            // Services
            StackPage {
                Component {
                    ServicesPage {
                        resetGroup: "services"
                    }
                }
                Component {
                    NotificationsPage {
                        resetGroup: "notifications"
                    }
                }
            }
        },
        Component {
            // Language & region
            StackPage {
                Component {
                    LanguageAndRegion {
                        resetGroup: "language"
                    }
                }
            }
        },
        Component {
            // Experiments
            StackPage {
                Component {
                    ExperimentsPage {
                        resetGroup: "experiments"
                    }
                }
            }
        },

        // About
        Component {
            // Updates
            StackPage {
                Component {
                    UpdatesPage {}
                }
            }
        },
        Component {
            StackPage {
                Component {
                    AboutPage {}
                }
            }
        }
    ]

    readonly property Component placeholderComp: Component {
        PlaceholderComp {}
    }

    component PlaceholderComp: Item {
        property NexusState nState // To avoid the warning from non-existent property

        ColumnLayout {
            anchors.centerIn: parent
            spacing: Tokens.padding.extraSmall

            MaterialIcon {
                Layout.alignment: Qt.AlignHCenter
                text: "handyman"
                color: Colours.palette.m3outlineVariant
                fontStyle: Tokens.font.icon.extraLarge
            }

            StyledText {
                Layout.alignment: Qt.AlignHCenter
                text: Tr.tr("Page under construction")
                color: Colours.palette.m3outlineVariant
                font: Tokens.font.title.large
            }

            StyledText {
                Layout.alignment: Qt.AlignHCenter
                text: Tr.tr("This page will be available in a future update.")
                color: Colours.palette.m3outlineVariant
                font: Tokens.font.body.large
            }
        }
    }
}
