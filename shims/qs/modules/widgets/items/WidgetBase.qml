import QtQuick

// What every widget is given.
Item {
    property var cfg // its settings, the defaults filled in
    property real s: 1 // its size, as a factor
    property bool live: true // whether it can be seen: animate and poll
    property bool editing
    property bool blank // nothing to show just now
    property string uid
    // The room a side handle has given it, 0 where it takes what it needs:
    // its parts grow and shrink into it, never its type.
    property real roomW
    property real roomH
    // The least it can be that way; 0 for as it stands.
    property real leastW
    property real leastH
}
