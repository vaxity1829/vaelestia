// Windows copy of qml/modules/bar/popouts/kblayout/KbLayoutModel.qml: the layouts
// are Windows' input languages rather than XKB's.
pragma ComponentBehavior: Bound

import QtQuick
import Vaelestia

Item {
    id: model

    property alias visibleModel: visibleModel
    property string activeLabel: ""
    readonly property alias activeIndex: keyboard.activeIndex

    function start() {
        rebuild();
    }

    function refresh() {
        keyboard.refresh();
        rebuild();
    }

    function switchTo(idx) {
        keyboard.switchTo(idx);
    }

    // The list shows the others; the one in use is named under it.
    function rebuild() {
        visibleModel.clear();
        activeLabel = "";
        keyboard.layouts.forEach((layout, index) => {
            if (index === keyboard.activeIndex)
                activeLabel = layout.label;
            else
                visibleModel.append({
                    layoutIndex: index,
                    token: layout.code,
                    label: layout.label
                });
        });
    }

    visible: false

    ListModel {
        id: visibleModel
    }

    KeyboardLayouts {
        id: keyboard

        onChanged: model.rebuild()
    }
}
