import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// A book the selected thing is in, with where it was first met there
// (GraphDetails).
Rectangle {
    id: met
    required property var modelData
    // The details it is a row of, and what scrolls them.
    property var details
    property Flickable scrolled
    objectName: "graphPlace"
    Layout.fillWidth: true
    Layout.leftMargin: -6
    implicitHeight: Math.max(win.touch ? 44 : 30, metText.implicitHeight + 10)
    radius: Math.min(4, theme.radius)
    color: metHover.hovered && modelData.readable ? theme.colors.selection : "transparent"
    Label {
        id: metText
        anchors.verticalCenter: parent.verticalCenter
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: 6
        anchors.rightMargin: met.modelData.readable ? 26 : 6
        // "The Lantern Tide · The Crossing"
        text: met.modelData.title + " · " + met.details.placeText(met.modelData)
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
    }
    // A book that can be opened here is a way to that place in it.
    Glyph {
        id: metMark
        visible: met.modelData.readable && met.details.inSight(metMark, met.scrolled.contentY, met.scrolled.height)
        anchors.right: parent.right
        anchors.rightMargin: 8
        anchors.verticalCenter: parent.verticalCenter
        name: win.rightToLeft ? "back" : "forward"
        size: 12
        color: theme.colors.muted
    }
    HoverHandler { id: metHover }
    TapHandler { enabled: met.modelData.readable; onTapped: met.details.go(met.modelData) }
}
