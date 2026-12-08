import QtQuick

// A note said at the bottom of the shelf, loaded only while there is
// something to say, and stacked above `below` while that one shows.
Loader {
    property Item below: null
    anchors { horizontalCenter: parent.horizontalCenter; bottom: below ? below.top : parent.bottom; bottomMargin: below ? 12 : 24 }
}
