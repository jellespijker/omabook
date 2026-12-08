import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The libraries a hub keeps (#329), set from a linked computer: each with its
// books, a new one made by its name, and one set aside, kept no more with its
// folder as it was, or kept again; setting one aside asks first.
ColumnLayout {
    id: page
    // The hub, as HubDesk shows it; its "libraryList" as the hub answers "libraries".
    property var hub: null
    property bool busy: false
    readonly property var list: hub && hub.libraryList ? hub.libraryList : ({})
    // The library whose setting aside waits for a yes.
    property string asiding: ""

    spacing: 8

    function begin() {
        asiding = ""
        made.text = ""
    }

    Label {
        objectName: "hubLibrariesTooOld"
        Layout.fillWidth: true
        visible: page.hub !== null && page.hub.libraryList === undefined
        wrapMode: Text.Wrap
        color: theme.colors.orange
        text: qsTr("The hub's libraries can't be set from this computer: update Omabook on the hub.")
    }
    Repeater {
        model: page.list.libraries || []
        delegate: RowLayout {
            required property var modelData
            Layout.fillWidth: true
            spacing: 8
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: page.asiding === modelData.name
                      ? qsTr("Set %1 aside? The hub keeps it no more: no sync, no work, no snapshots, until it is kept again. Its folder stays as it is.").arg(modelData.name)
                      : qsTr("%1: %Ln books", "", modelData.books).arg(modelData.name)
                color: page.asiding === modelData.name ? theme.colors.orange : theme.foreground
            }
            AppButton {
                objectName: "hubLibraryAside"
                visible: page.asiding !== modelData.name
                enabled: !page.busy
                text: qsTr("Set Aside…")
                onClicked: page.asiding = modelData.name
            }
            AppButton {
                objectName: "hubLibraryAsideYes"
                visible: page.asiding === modelData.name
                enabled: !page.busy
                text: qsTr("Set Aside")
                onClicked: {
                    hubsDesk.keepLibrary(page.hub.host, modelData.name, false)
                    page.asiding = ""
                }
            }
            AppButton {
                visible: page.asiding === modelData.name
                text: qsTr("Cancel")
                onClicked: page.asiding = ""
            }
        }
    }
    Label {
        Layout.fillWidth: true
        visible: (page.list.aside || []).length > 0
        font.bold: true
        text: qsTr("Set aside")
    }
    Repeater {
        model: page.list.aside || []
        delegate: RowLayout {
            required property string modelData
            Layout.fillWidth: true
            spacing: 8
            Label {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                color: theme.colors.muted
                text: modelData
            }
            AppButton {
                objectName: "hubLibraryKeep"
                enabled: !page.busy
                text: qsTr("Keep Again")
                onClicked: hubsDesk.keepLibrary(page.hub.host, modelData, true)
            }
        }
    }
    RowLayout {
        Layout.fillWidth: true
        visible: page.list.libraries !== undefined
        spacing: 8
        TextField {
            id: made
            objectName: "hubLibraryName"
            Layout.fillWidth: true
            placeholderText: qsTr("A new library's name")
            Accessible.name: qsTr("Name")
            onAccepted: make.clicked()
        }
        AppButton {
            id: make
            objectName: "hubLibraryMake"
            enabled: !page.busy && made.text.trim() !== ""
            text: qsTr("Make on the Hub")
            onClicked: {
                hubsDesk.makeLibrary(page.hub.host, made.text)
                made.text = ""
            }
        }
    }
    Label {
        objectName: "hubLibrariesChanged"
        readonly property var last: page.list.changes && page.list.changes.length > 0 ? page.list.changes[0] : null
        Layout.fillWidth: true
        visible: last !== null
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
        color: theme.colors.muted
        font.pixelSize: 12
        text: last === null ? "" : qsTr("Last changed by %1, %2.").arg(last.computer).arg(new Date(last.at).toLocaleString(Qt.locale(), Locale.ShortFormat))
    }
}
