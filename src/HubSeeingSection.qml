import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The model a hub sees pictures with (#457), below its AI on the AI page: it
// reads the spines in the photos a phone sends the hub of a shelf. Its
// provider (the hub's AI server, a server by its address, or Gemini), model,
// key and whether the photos may go to someone else's computer, saved on the
// hub; and a Test with a picture, which the hub runs. No book is sent to it,
// so saving asks no count of books. Shown only for a hub that answers it.
ColumnLayout {
    id: section
    // The hub, as HubDesk shows it; its "ai" as the hub answers.
    property var hub: null
    property bool busy: false
    // While the AI above waits for a yes, nothing else is saved.
    property bool waiting: false

    readonly property var seeing: hub && hub.ai && hub.ai.pictures ? hub.ai.pictures : null
    readonly property var now: seeing || ({})
    readonly property var test: hub && hub.ai && hub.ai.test && hub.ai.test.capability === "pictures" ? hub.ai.test : ({})
    // Taken as the page opens: a list made again would move the choice under the person's hand.
    property var providers: []
    readonly property string provider: choice.currentIndex >= 0 ? providers[choice.currentIndex] : ""
    readonly property bool addressed: provider === "custom"
    readonly property bool keyed: provider === "custom" || provider === "gemini"

    visible: seeing !== null
    spacing: 8

    function begin() {
        providers = now.providers || []
        choice.currentIndex = providers.indexOf(now.provider)
        address.text = now.provider === "custom" ? now.address || "" : ""
        model.text = now.model || ""
        hosted.checked = now.hosted === true
        key.text = ""
        forget.checked = false
    }
    // What the form holds, as the hub takes a change of seeing pictures.
    function change() {
        const asked = { "capability": "pictures", "provider": provider, "hosted": hosted.checked }
        if (addressed && address.text.trim() !== "")
            asked.address = address.text.trim()
        if (model.text.trim() !== "")
            asked.model = model.text.trim()
        if (keyed && forget.checked)
            asked.forget_key = true
        else if (keyed && key.text !== "")
            asked.key = key.text
        return asked
    }
    function named(id) {
        switch (id) {
        case "ai-server": return qsTr("The hub's AI server")
        case "custom": return qsTr("A server by its address")
        case "gemini": return qsTr("Gemini")
        }
        return id
    }
    // A change that went through leaves no key in the form.
    Connections {
        target: hubsDesk
        function onAiApplied(host) {
            if (section.hub && section.hub.host === host) {
                key.text = ""
                forget.checked = false
            }
        }
    }

    Label {
        Layout.fillWidth: true
        Layout.topMargin: 8
        font.bold: true
        text: qsTr("Seeing pictures")
    }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        color: theme.colors.muted
        font.pixelSize: 12
        text: qsTr("The hub reads the spines in a phone's photos of a shelf with this. The photos may show your home.")
    }
    Label {
        objectName: "hubPicturesNow"
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
        color: theme.colors.orange
        text: section.now.usable && !section.now.usable.available ? qsTr("The hub can't read spines with it: %1").arg(section.now.usable.message) : ""
        visible: text !== ""
    }
    ComboBox {
        id: choice
        objectName: "hubPicturesProvider"
        Layout.fillWidth: true
        model: section.providers.map(section.named)
        Accessible.name: qsTr("Provider for seeing pictures")
    }
    TextField {
        id: address
        objectName: "hubPicturesAddress"
        Layout.fillWidth: true
        visible: section.addressed
        placeholderText: qsTr("Address, as the hub reaches it")
        Accessible.name: qsTr("Address of the server that sees pictures")
        inputMethodHints: Qt.ImhUrlCharactersOnly | Qt.ImhNoAutoUppercase
    }
    Label {
        Layout.fillWidth: true
        visible: section.addressed && section.now.in_clear === true
        wrapMode: Text.Wrap
        color: theme.colors.orange
        font.pixelSize: 12
        text: qsTr("The address now set sends the photos unencrypted across a network.")
    }
    TextField {
        id: model
        objectName: "hubPicturesModel"
        Layout.fillWidth: true
        visible: section.provider !== ""
        placeholderText: section.provider === "ai-server" ? qsTr("Model that sees pictures (the AI server's main model unless said)")
                                                          : qsTr("Model that sees pictures (the provider's own unless said)")
        Accessible.name: qsTr("Model for seeing pictures")
        inputMethodHints: Qt.ImhNoAutoUppercase
    }
    TextField {
        id: key
        objectName: "hubPicturesKey"
        Layout.fillWidth: true
        visible: section.keyed
        enabled: !forget.checked
        echoMode: TextInput.Password
        placeholderText: section.now.key && section.provider === section.now.provider ? qsTr("A key is set. Type another to replace it.")
                                                                                      : qsTr("Key, if the provider takes one")
        Accessible.name: qsTr("Key for seeing pictures")
    }
    CheckBox {
        id: forget
        objectName: "hubPicturesForget"
        Layout.fillWidth: true
        visible: section.keyed && section.now.key === true && section.provider === section.now.provider
        text: qsTr("Forget the key set")
    }
    CheckBox {
        id: hosted
        objectName: "hubPicturesHosted"
        Layout.fillWidth: true
        visible: section.provider !== ""
        text: qsTr("The photos may go to someone else's computer")
    }
    Flow {
        Layout.fillWidth: true
        spacing: 6
        AppButton {
            objectName: "hubPicturesSave"
            enabled: !section.busy && !section.waiting && section.provider !== "" && !(section.hub && section.hub.ai && section.hub.ai.unreadable)
            text: qsTr("Save on the Hub")
            Accessible.description: qsTr("Saves the model that sees pictures on the hub.")
            onClicked: hubsDesk.setAi(section.hub.host, section.change())
        }
        AppButton {
            objectName: "hubPicturesTest"
            enabled: !section.busy && !section.waiting
            text: qsTr("Test on the Hub")
            Accessible.description: qsTr("The hub shows it one small picture of a drawn word, through the settings saved.")
            onClicked: hubsDesk.testAi(section.hub.host, false, true)
        }
        AppButton {
            objectName: "hubPicturesTestOnce"
            visible: section.test.why === "hosted-not-allowed"
            enabled: !section.busy
            text: qsTr("Send the Test")
            onClicked: hubsDesk.testAi(section.hub.host, true, true)
        }
    }
    Label {
        objectName: "hubPicturesTested"
        Layout.fillWidth: true
        visible: text !== ""
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
        color: section.test.state === "failed" ? theme.colors.orange : theme.foreground
        text: section.test.state === "running" ? qsTr("Testing…")
            : section.test.state === "passed" ? qsTr("The hub got an answer in %1 s: “%2”").arg((Number(section.test.ms) / 1000).toLocaleString(Qt.locale(), 'f', 1)).arg(section.test.said)
            : section.test.state !== "failed" ? ""
            : section.test.why === "hosted-not-allowed" ? qsTr("That is someone else's computer, and the photos may not go there. Send this one test there?")
            : qsTr("The test failed on the hub: %1").arg(section.test.message || section.test.why)
    }
}
