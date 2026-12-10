import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// A relation of the thing in its details (GraphDetails): how it reads from
// the thing, the way to the other end, and taking it out. One a reference
// work's page placed says so under it, with the page (#451).
ColumnLayout {
    id: row
    // A row of GraphBrowser.details' relations.
    property var relation: ({})
    Layout.fillWidth: true
    spacing: 0

    signal jump(var id)
    signal unlink(var relation)

    Rectangle {
        id: line
        objectName: "graphRelation"
        // "mentor of → Aldo" for what it does, "Aldo → mentor of"
        // for what is done to it: the selected node is at the open end.
        readonly property string arrow: win.rightToLeft ? "←" : "→"
        Layout.fillWidth: true
        Layout.leftMargin: -6
        implicitHeight: Math.max(win.touch ? 44 : 32, lines.implicitHeight + 10)
        radius: Math.min(4, theme.radius)
        color: relationHover.hovered ? theme.colors.selection : "transparent"
        Accessible.role: Accessible.Button
        Accessible.name: row.relation.outgoing ? row.relation.relation + " " + row.relation.otherName
                                            : row.relation.otherName + " " + row.relation.relation

        ColumnLayout {
            id: lines
            anchors.verticalCenter: parent.verticalCenter
            anchors.left: parent.left
            anchors.right: drop.visible ? drop.left : parent.right
            anchors.leftMargin: 6
            anchors.rightMargin: 6
            spacing: 1
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Label {
                    visible: row.relation.outgoing
                    text: row.relation.relation
                    color: Qt.alpha(theme.foreground, 0.7)
                    elide: Text.ElideRight
                    Layout.maximumWidth: lines.width * 0.5
                }
                Label {
                    visible: row.relation.outgoing
                    text: line.arrow
                    color: theme.colors.muted
                }
                GraphKind {
                    kind: row.relation.otherKind
                    size: 16
                }
                Label {
                    objectName: "graphRelationName"
                    Layout.fillWidth: row.relation.outgoing
                    Layout.maximumWidth: row.relation.outgoing ? -1 : lines.width * 0.5
                    text: row.relation.otherName
                    elide: Text.ElideRight
                }
                Label {
                    visible: !row.relation.outgoing
                    text: line.arrow
                    color: theme.colors.muted
                }
                Label {
                    visible: !row.relation.outgoing
                    Layout.fillWidth: true
                    text: row.relation.relation
                    color: Qt.alpha(theme.foreground, 0.7)
                    elide: Text.ElideRight
                }
            }
            // "echoes → Tide-binding", and under it "in The Salt Clock".
            Label {
                objectName: "graphRelationFrom"
                Layout.fillWidth: true
                visible: text !== ""
                text: (row.relation.otherFrom || "") !== "" ? qsTr("in %1").arg(row.relation.otherFrom) : ""
                color: theme.accent
                font.pixelSize: 12
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
            }
            Label {
                Layout.fillWidth: true
                visible: text !== ""
                text: row.relation.note
                color: theme.colors.muted
                font.pixelSize: 12
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
            }
        }
        // Taking the relation out, for a pointer over it or a finger.
        Rectangle {
            id: drop
            objectName: "graphUnlink"
            visible: relationHover.hovered || win.touch
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.rightMargin: 4
            width: win.touch ? 36 : 24
            height: width
            radius: Math.min(4, theme.radius)
            color: dropHover.hovered ? theme.background : "transparent"
            Glyph {
                anchors.centerIn: parent
                name: "cross"
                size: 12
                color: Qt.alpha(theme.foreground, 0.6)
            }
            HoverHandler { id: dropHover }
            TapHandler { onTapped: row.unlink(row.relation) }
        }
        HoverHandler { id: relationHover }
        // The rest of the row goes to the node at the other end.
        Item {
            anchors.fill: parent
            anchors.rightMargin: drop.visible ? drop.width + 8 : 0
            TapHandler { onTapped: row.jump(row.relation.other) }
        }
    }
    LookedUpSource {
        Layout.fillWidth: true
        about: row.relation.outgoing ? row.relation.relation + " " + row.relation.otherName
                                     : row.relation.otherName + " " + row.relation.relation
        page: row.relation.lookedUp || ({})
    }
}
