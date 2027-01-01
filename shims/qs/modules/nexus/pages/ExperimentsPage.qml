pragma ComponentBehavior: Bound

// Things that are not finished, off until asked for.
import QtQuick
import QtQuick.Layouts
import Caelestia.Config
import Caelestia.I18n
import Caelestia.Windows
import qs.components
import qs.services
import qs.modules.nexus.common
import qs.modules.widgets

PageBase {
    id: root

    title: Tr.tr("Experiments")

    ColumnLayout {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        width: root.cappedWidth
        spacing: Tokens.spacing.extraSmall / 2

        SectionHeader {
            first: true
            text: Tr.tr("Experimental settings")
        }

        ToggleRow {
            first: true
            last: !RustEdition.enabled
            text: Tr.tr("Rust Edition")
            subtext: {
                if (!RustEdition.enabled)
                    return Tr.tr("Try the parts of Vaelestia rewritten in Rust");
                return RustEdition.drawing ? Tr.tr("On") : Tr.tr("The Rust program would not start, so nothing has changed");
            }
            checked: RustEdition.enabled
            onToggled: WinShell.set("rustEdition", checked)
        }

        Part {
            key: "rustVisualiser"
            text: Tr.tr("Visualiser")
            subtext: Tr.tr("The visualiser widget's bars")
        }

        Part {
            key: "rustLyrics"
            text: Tr.tr("Lyrics")
            subtext: Tr.tr("The lyrics widget's words, their scrolling and lighting up")
        }

        Part {
            key: "rustSystem"
            text: Tr.tr("System gauges")
            subtext: Tr.tr("The system widget's rings, meters and figures")
        }

        Part {
            last: true
            key: "rustMedia"
            text: Tr.tr("Media progress")
            subtext: Tr.tr("How far the song is, on the media widget")
        }

        StyledText {
            Layout.fillWidth: true
            Layout.topMargin: Tokens.spacing.medium
            Layout.leftMargin: Tokens.padding.large
            Layout.rightMargin: Tokens.padding.large
            wrapMode: Text.WordWrap
            color: Colours.palette.m3onSurfaceVariant
            text: Tr.tr("What moves on the desktop widgets is drawn by a small program of its own, on the processor, so Qt's widgets stay still meanwhile. While editing widgets it is all Qt's again. Everything else is unchanged.")
        }
    }

    component Part: ToggleRow {
        required property string key

        visible: RustEdition.enabled
        checked: WinShell.options[key] ?? true
        onToggled: WinShell.set(key, checked)
    }
}
