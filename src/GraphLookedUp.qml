import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Omabook

// What the reference works say of a thing, in its details (#451): its other
// names a work's page gave, each with the page; and, where a work found
// several pages by its name and it isn't clear which, the question, with
// each page to open and choose, or none of them. Nothing of those pages is
// placed until the person says.
ColumnLayout {
    id: section
    // GraphBrowser.details.
    property var node: ({})
    readonly property var names: node.lookedUpNames || []
    visible: names.length > 0 || choice.waiting.length > 0
    spacing: 4

    ReferenceChoice {
        id: choice
        source: backend
        thing: section.node.id || 0
    }

    Repeater {
        model: section.names
        delegate: ColumnLayout {
            id: name
            required property var modelData
            Layout.fillWidth: true
            spacing: 0
            Label {
                Layout.fillWidth: true
                text: name.modelData.name
                color: theme.colors.muted
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
            }
            LookedUpSource {
                Layout.fillWidth: true
                about: name.modelData.name
                page: name.modelData.lookedUp
            }
        }
    }

    Repeater {
        model: choice.waiting
        delegate: ColumnLayout {
            id: work
            required property var modelData
            objectName: "lookupCard"
            Layout.fillWidth: true
            Layout.topMargin: 8
            spacing: 4
            Label {
                Layout.fillWidth: true
                text: qsTr("Which page of %1 is this? Nothing of them is placed until you say.", "a reference work").arg(work.modelData.title)
                font.bold: true
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
            }
            Repeater {
                model: work.modelData.candidates
                delegate: Flow {
                    id: candidate
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 8
                    Label {
                        width: Math.min(implicitWidth, candidate.width)
                        text: candidate.modelData.title
                        wrapMode: Text.Wrap
                        textFormat: Text.PlainText
                    }
                    AppButton {
                        objectName: "lookupPick"
                        readonly property string page: candidate.modelData.id
                        wraps: true
                        width: Math.min(implicitWidth, candidate.width)
                        enabled: !choice.busy
                        text: qsTr("This one")
                        focusPolicy: Qt.NoFocus
                        Accessible.name: qsTr("This one: %1", "a page of a reference work").arg(candidate.modelData.title)
                        onClicked: choice.pick(work.modelData.work, candidate.modelData.id)
                    }
                    AppButton {
                        wraps: true
                        width: Math.min(implicitWidth, candidate.width)
                        visible: (candidate.modelData.link || "") !== ""
                        text: qsTr("Open the page")
                        focusPolicy: Qt.NoFocus
                        Accessible.name: qsTr("Open the page of %1", "what a reference work said").arg(candidate.modelData.title)
                        onClicked: Qt.openUrlExternally(candidate.modelData.link)
                    }
                }
            }
            AppButton {
                objectName: "lookupNone"
                wraps: true
                Layout.maximumWidth: work.width
                enabled: !choice.busy
                text: choice.busy ? qsTr("Reading the page…") : qsTr("None of these")
                focusPolicy: Qt.NoFocus
                onClicked: choice.refuse(work.modelData.work)
            }
        }
    }
    Label {
        objectName: "lookupProblem"
        Layout.fillWidth: true
        visible: text !== ""
        text: choice.problem
        color: theme.colors.muted
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
    }
}
