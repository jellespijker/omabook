import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Omabook

// An event of real history on its card (#321): the date looked up in
// Wikidata, marked as such, with its page there to open; or, where it isn't
// clear which event it is, the question, with each one found. What the person
// takes or refuses here stands over what was found by itself.
ColumnLayout {
    id: section
    property var browser
    property var event: ({})
    readonly property var history: event.history || ({})
    visible: !!history.offered
    spacing: 4

    ChronologyHistory {
        id: lookup
        browser: section.browser
    }

    Label {
        objectName: "chronologyLookedUp"
        Layout.fillWidth: true
        visible: !!section.history.item
        text: section.history.item ? qsTr("Looked up in Wikidata: %1, %2", "what was found, and when it happened")
                                     .arg(section.history.item.label).arg(section.history.item.when) : ""
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
    }
    Label {
        Layout.fillWidth: true
        visible: !!section.history.item && !!section.history.item.julian
        text: qsTr("A date of the Julian calendar.")
        color: theme.colors.muted
        wrapMode: Text.Wrap
    }
    Label {
        objectName: "chronologyWhich"
        Layout.fillWidth: true
        visible: section.history.state === "asked"
        text: qsTr("Which event is this? Nothing is placed until you say.")
        font.bold: true
        wrapMode: Text.Wrap
    }
    Repeater {
        model: section.history.state === "asked" ? section.history.candidates : []
        delegate: ColumnLayout {
            id: candidate
            required property var modelData
            Layout.fillWidth: true
            spacing: 2
            Label {
                Layout.fillWidth: true
                text: qsTr("%1, %2", "an event, and when it happened").arg(candidate.modelData.label).arg(candidate.modelData.when)
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
            }
            Label {
                Layout.fillWidth: true
                visible: text !== ""
                text: candidate.modelData.description
                color: theme.colors.muted
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
            }
            Flow {
                Layout.fillWidth: true
                spacing: 8
                AppButton {
                    wraps: true
                    width: Math.min(implicitWidth, parent.width)
                    objectName: "chronologyPick"
                    text: qsTr("This one")
                    focusPolicy: Qt.NoFocus
                    onClicked: lookup.pick(section.event.id, candidate.modelData.id)
                }
                AppButton {
                    wraps: true
                    width: Math.min(implicitWidth, parent.width)
                    text: qsTr("Open in Wikidata")
                    focusPolicy: Qt.NoFocus
                    onClicked: Qt.openUrlExternally(candidate.modelData.url)
                }
            }
        }
    }
    Label {
        Layout.fillWidth: true
        visible: section.history.state === "none"
        text: qsTr("Wikidata knows no dated event by that name.")
        color: theme.colors.muted
        wrapMode: Text.Wrap
    }
    Label {
        objectName: "chronologyLookupProblem"
        Layout.fillWidth: true
        visible: text !== ""
        text: lookup.problem
        color: theme.colors.muted
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
    }
    Flow {
        Layout.fillWidth: true
        spacing: 8
        AppButton {
            wraps: true
            width: Math.min(implicitWidth, parent.width)
            objectName: "chronologySource"
            visible: !!section.history.item
            text: qsTr("Open in Wikidata")
            focusPolicy: Qt.NoFocus
            onClicked: Qt.openUrlExternally(section.history.item.url)
        }
        AppButton {
            wraps: true
            width: Math.min(implicitWidth, parent.width)
            objectName: "chronologyNotThis"
            visible: !!section.history.item || section.history.state === "asked"
            text: qsTr("None of these")
            focusPolicy: Qt.NoFocus
            onClicked: lookup.refuse(section.event.id)
        }
        AppButton {
            wraps: true
            width: Math.min(implicitWidth, parent.width)
            objectName: "chronologyLookUp"
            visible: !!section.history.canLookUp
            enabled: !lookup.busy
            text: lookup.busy ? qsTr("Looking up…") : qsTr("Look up its date in Wikidata")
            focusPolicy: Qt.NoFocus
            onClicked: lookup.lookUp(section.event.id)
        }
    }
}
