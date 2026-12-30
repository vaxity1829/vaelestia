import QtQuick

// What every widget is given.
Item {
    property var cfg // its settings, the defaults filled in
    property real s: 1 // its size, as a factor
    property bool live: true // whether it can be seen: animate and poll
    property bool editing
    property bool blank // nothing to show just now
    property string uid
}
