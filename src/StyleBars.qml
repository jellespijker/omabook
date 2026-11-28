import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// How many sentences there are of each length: a bar per range of lengths,
// from the shortest, in the reading direction.
RowLayout {
    id: bars
    // [{from, to, count}], the last without "to".
    property var histogram: []
    readonly property real most: Math.max(1, ...histogram.map(bar => bar.count))
    spacing: 2
    Accessible.role: Accessible.Chart
    Accessible.name: qsTr("Sentence lengths: %1").arg(
        histogram.map(bar => qsTr("%1 words: %2 sentences").arg(range(bar)).arg(bar.count)).join("; "))

    function range(bar) {
        const from = Number(bar.from).toLocaleString(Qt.locale(), 'f', 0)
        return bar.to === undefined ? qsTr("%1+").arg(from) : from
    }

    Repeater {
        model: bars.histogram
        ColumnLayout {
            id: bar
            required property var modelData
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            spacing: 2
            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: 44
                Rectangle {
                    objectName: "styleBar"
                    anchors.bottom: parent.bottom
                    width: parent.width
                    height: Math.max(1, Math.round(parent.height * bar.modelData.count / bars.most))
                    color: theme.accent
                }
            }
            Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                text: bars.range(bar.modelData)
                color: theme.colors.muted
                font.pixelSize: 10
                elide: Text.ElideRight
            }
        }
    }
}
