// Stand-in for Qt 6.11's QtQuick.Templates.DoubleSpinBox, which upstream's
// StyledSpinBox builds on and Qt 6.9 does not have.
import QtQuick
import QtQuick.Templates as T

T.Control {
    id: root

    property real from: 0
    property real to: 99
    property real value: 0
    property real stepSize: 1
    property int decimals: 2
    property bool editable: false

    // Typed so that `up.indicator: ...` compiles in the deriving file.
    component Arrow: QtObject {
        property Item indicator
    }

    readonly property Arrow up: Arrow {}
    readonly property Arrow down: Arrow {}

    property var validator: DoubleValidator {
        bottom: Math.min(root.from, root.to)
        top: Math.max(root.from, root.to)
        decimals: root.decimals
        notation: DoubleValidator.StandardNotation
        locale: root.locale.name
    }

    signal valueModified

    function textFromValue(value: real, locale: var): string {
        return Number(value).toLocaleString(locale, "f", decimals);
    }

    function valueFromText(text: string, locale: var): real {
        return Number.fromLocaleString(locale, text);
    }

    function increase(): void {
        value = Math.min(to, value + stepSize);
    }

    function decrease(): void {
        value = Math.max(from, value - stepSize);
    }

    Component.onCompleted: {
        if (up.indicator)
            up.indicator.parent = root;
        if (down.indicator)
            down.indicator.parent = root;
    }

    // Commits typed text and restores the display binding it replaced.
    Connections {
        function onEditingFinished(): void {
            const field = root.contentItem as TextInput;
            let typed;
            try {
                typed = root.valueFromText(field.text, root.locale);
            } catch (e) {
                typed = root.value;
            }
            const clamped = Math.max(root.from, Math.min(root.to, typed));
            if (clamped !== root.value) {
                root.value = clamped;
                root.valueModified();
            }
            field.text = Qt.binding(() => root.textFromValue(root.value, root.locale));
        }

        target: root.contentItem
        ignoreUnknownSignals: true
    }
}
