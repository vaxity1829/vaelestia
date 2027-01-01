// Windows copy of qml/modules/nexus/WindowFactory.qml: the window is called Settings.
pragma Singleton

import QtQuick
import Quickshell
import Caelestia.Config
import Caelestia.I18n
import qs.components
import qs.services
import qs.modules.nexus
import Vaelestia

Singleton {
    id: root

    // How many Settings windows are up.
    property int open

    function create(parent: Item, props: var): void {
        nexusComp.createObject(parent ?? dummy, props);
    }

    QtObject {
        id: dummy
    }

    Component {
        id: nexusComp

        FloatingWindow {
            id: win

            tiled: true
            color: Colours.tPalette.m3surface
            surfaceFormat.opaque: false

            BackdropBlur {
                anchors.fill: parent
                active: Colours.transparency.enabled
                shapes: [[0, 0, width, height, 8]]
            }

            onVisibleChanged: {
                if (!visible)
                    destroy();
            }
            Component.onCompleted: root.open++
            Component.onDestruction: if (root)
                root.open--

            implicitWidth: nexus.implicitWidth
            implicitHeight: nexus.implicitHeight

            minimumSize.width: contentItem.Tokens.sizes.nexus.minWidth
            minimumSize.height: contentItem.Tokens.sizes.nexus.minHeight

            contentItem.Config.screen: screen.name
            contentItem.Tokens.screen: screen.name

            title: Tr.tr("Settings - %1").arg(PageRegistry.pages[nexus.nState.currentPageIdx].label)

            Nexus {
                id: nexus

                anchors.fill: parent
                nState.screen: win.screen
                nState.isWindow: true
                onClose: win.destroy()
            }

            // With no title bar, the top edge moves the window.
            Item {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.rightMargin: 60
                height: 20

                DragHandler {
                    target: null
                    onActiveChanged: if (active)
                        win.startSystemMove()
                }
            }
            Behavior on color {
                CAnim {}
            }
        }
    }
}
