import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// What a reference work's page placed of a thing says so, under it (#451):
// the work and its page, and a way to the page, for the reader to check.
Flow {
    id: source
    objectName: "lookedUpSource"
    // What it says ("same as Hoid", or another name), as a screen reader hears it with the page.
    property string about: ""
    // GraphRelationRows::source: {work, page, link}; empty for what no page placed.
    property var page: ({})
    readonly property string link: page.link || ""
    visible: link !== ""
    spacing: 6

    Label {
        width: Math.min(implicitWidth, source.width)
        text: qsTr("From %1, page “%2”", "a reference work, and its page").arg(source.page.work || "").arg(source.page.page || "")
        color: theme.colors.muted
        font.pixelSize: 12
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
    }
    AppButton {
        objectName: "lookedUpOpen"
        wraps: true
        width: Math.min(implicitWidth, source.width)
        text: qsTr("Open the page")
        focusPolicy: Qt.NoFocus
        Accessible.name: qsTr("Open the page of %1", "what a reference work said").arg(source.about)
        onClicked: Qt.openUrlExternally(source.link)
    }
}
