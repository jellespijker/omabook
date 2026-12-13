import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The AI a hub does its background work with (#329), set from a linked
// computer: its provider, server, model, key and whether the work may go to
// someone else's computer, saved on the hub; and a Test the hub runs, so it
// says what the hub can reach, not this computer. A key typed here goes to the
// hub and is never shown back. Where hosted work is allowed, saving says first
// how many books and about how much would be sent, and waits for a yes. Below
// it, the model the hub sees a phone's photos with (HubSeeingSection, #457).
ColumnLayout {
    id: page
    // The hub, as HubDesk shows it; its "ai" as the hub answers.
    property var hub: null
    property bool busy: false

    readonly property var ai: hub && hub.ai ? hub.ai : ({})
    readonly property var confirm: hub && hub.aiConfirm ? hub.aiConfirm : null
    // The quick model's Test: one of seeing pictures is shown below, with it.
    readonly property var test: ai.test && ai.test.capability !== "pictures" ? ai.test : ({})
    // Taken as the page opens: a list made again would move the choice under the person's hand.
    property var providers: []
    // The form stays as it is while it waits for a yes, which is to it.
    readonly property bool open: confirm === null
    readonly property string provider: choice.currentIndex >= 0 ? providers[choice.currentIndex] : ""
    readonly property bool addressed: provider === "ollama" || provider === "custom"
    readonly property bool chosen: provider !== "" && provider !== "off"

    spacing: 8

    function begin() {
        providers = ai.providers || []
        choice.currentIndex = providers.indexOf(ai.provider)
        address.text = ai.provider === "ollama" || ai.provider === "custom" ? ai.address || "" : ""
        model.text = ai.model || ""
        hosted.checked = ai.hosted === true
        key.text = ""
        forget.checked = false
        seeing.begin()
        if (hub)
            hubsDesk.leaveAiConfirm(hub.host)
    }
    // What the form holds, as the hub takes a change; `books`, those confirmed.
    function change(books) {
        const asked = { "provider": provider, "hosted": chosen && hosted.checked }
        if (addressed && address.text.trim() !== "")
            asked.address = address.text.trim()
        if (chosen && model.text.trim() !== "")
            asked.model = model.text.trim()
        if (chosen && forget.checked)
            asked.forget_key = true
        else if (chosen && key.text !== "")
            asked.key = key.text
        if (books !== undefined)
            asked.confirm = { "books": books }
        return asked
    }
    function save(books) {
        if (!busy && provider !== "")
            hubsDesk.setAi(hub.host, change(books))
    }
    function named(id) {
        switch (id) {
        case "off": return qsTr("Off: no background work")
        case "ollama": return qsTr("Ollama")
        case "openai": return qsTr("OpenAI")
        case "custom": return qsTr("A server by its address")
        case "gemini": return qsTr("Gemini")
        }
        return id
    }
    // A change that went through leaves no key in the form.
    Connections {
        target: hubsDesk
        function onAiApplied(host) {
            if (page.hub && page.hub.host === host) {
                key.text = ""
                forget.checked = false
            }
        }
    }

    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        color: theme.colors.muted
        font.pixelSize: 12
        text: qsTr("The hub builds the books' knowledge graphs with this. Its settings are its own: this computer's AI stays as it is.")
    }
    Label {
        objectName: "hubAiNow"
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
        color: page.ai.usable && page.ai.usable.available ? theme.foreground : theme.colors.orange
        text: page.ai.unreadable ? qsTr("The hub can't read its config.json, so it changes nothing: mend the file on the hub.")
            : page.ai.provider === "other" ? qsTr("It uses an AI set up on the hub itself. Choosing one here replaces it.")
            : page.ai.usable && !page.ai.usable.available ? qsTr("The hub can't use it for its work: %1").arg(page.ai.usable.message)
            : ""
        visible: text !== ""
    }
    ComboBox {
        id: choice
        objectName: "hubAiProvider"
        Layout.fillWidth: true
        model: page.providers.map(page.named)
        enabled: page.open
        Accessible.name: qsTr("Provider")
    }
    TextField {
        id: address
        objectName: "hubAiAddress"
        Layout.fillWidth: true
        visible: page.addressed
        enabled: page.open
        placeholderText: page.provider === "ollama" ? qsTr("Address, as the hub reaches it (http://localhost:11434 unless said)")
                                                    : qsTr("Address, as the hub reaches it")
        Accessible.name: qsTr("Address")
        inputMethodHints: Qt.ImhUrlCharactersOnly | Qt.ImhNoAutoUppercase
    }
    Label {
        Layout.fillWidth: true
        visible: page.addressed && page.ai.in_clear === true
        wrapMode: Text.Wrap
        color: theme.colors.orange
        font.pixelSize: 12
        text: qsTr("The address now set sends the books' text unencrypted across a network.")
    }
    TextField {
        id: model
        objectName: "hubAiModel"
        Layout.fillWidth: true
        visible: page.chosen
        enabled: page.open
        placeholderText: qsTr("Model (the provider's own unless said)")
        Accessible.name: qsTr("Model")
        inputMethodHints: Qt.ImhNoAutoUppercase
    }
    TextField {
        id: key
        objectName: "hubAiKey"
        Layout.fillWidth: true
        visible: page.chosen
        enabled: page.open && !forget.checked
        echoMode: TextInput.Password
        placeholderText: page.ai.key && page.provider === page.ai.provider ? qsTr("A key is set. Type another to replace it.")
                                                                          : qsTr("Key, if the provider takes one")
        Accessible.name: qsTr("Key")
    }
    Label {
        Layout.fillWidth: true
        visible: page.chosen && page.ai.key_from_environment === true && page.provider === page.ai.provider
        wrapMode: Text.Wrap
        color: theme.colors.muted
        font.pixelSize: 12
        text: qsTr("The hub's environment gives a key, which wins over one set here.")
    }
    CheckBox {
        id: forget
        objectName: "hubAiForget"
        Layout.fillWidth: true
        visible: page.chosen && page.ai.key === true && page.provider === page.ai.provider
        enabled: page.open
        text: qsTr("Forget the key set")
    }
    CheckBox {
        id: hosted
        objectName: "hubAiHosted"
        Layout.fillWidth: true
        visible: page.chosen
        enabled: page.open
        text: qsTr("The work may go to someone else's computer")
    }
    // Nothing is changed yet: what a yes would send.
    Label {
        objectName: "hubAiConfirm"
        Layout.fillWidth: true
        visible: page.confirm !== null
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
        color: theme.colors.orange
        font.bold: true
        text: page.confirm === null ? ""
            : qsTr("%Ln books wait: the hub would send up to about %1 characters of them, in %2 requests, to %3, and every book synced to it later. Allow this?", "", page.confirm.books)
                  .arg(Number(page.confirm.characters).toLocaleString(Qt.locale(), 'f', 0)).arg(page.confirm.requests).arg(page.confirm.to)
    }
    Flow {
        Layout.fillWidth: true
        spacing: 6
        AppButton {
            objectName: "hubAiSave"
            visible: page.confirm === null
            enabled: !page.busy && page.provider !== "" && !page.ai.unreadable
            primary: true
            text: qsTr("Save on the Hub")
            onClicked: page.save()
        }
        AppButton {
            objectName: "hubAiAllow"
            visible: page.confirm !== null
            enabled: !page.busy
            text: qsTr("Allow and Save")
            onClicked: page.save(page.confirm.books)
        }
        AppButton {
            objectName: "hubAiRefuse"
            visible: page.confirm !== null
            text: qsTr("Cancel")
            onClicked: hubsDesk.leaveAiConfirm(page.hub.host)
        }
        AppButton {
            objectName: "hubAiTest"
            enabled: !page.busy && page.confirm === null
            text: qsTr("Test on the Hub")
            Accessible.description: qsTr("The hub sends one small request, with nothing of any book, through the settings saved.")
            onClicked: hubsDesk.testAi(page.hub.host, false)
        }
        AppButton {
            objectName: "hubAiTestOnce"
            visible: page.test.why === "hosted-not-allowed"
            enabled: !page.busy
            text: qsTr("Send the Test")
            onClicked: hubsDesk.testAi(page.hub.host, true)
        }
    }
    Label {
        objectName: "hubAiTested"
        Layout.fillWidth: true
        visible: text !== ""
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
        color: page.test.state === "failed" ? theme.colors.orange : theme.foreground
        text: page.test.state === "running" ? qsTr("Testing…")
            : page.test.state === "passed" ? qsTr("The hub got an answer in %1 s: “%2”").arg((Number(page.test.ms) / 1000).toLocaleString(Qt.locale(), 'f', 1)).arg(page.test.said)
            : page.test.state !== "failed" ? ""
            : page.test.why === "hosted-not-allowed" ? qsTr("That is someone else's computer, and hosted work isn't allowed. Send this one test there?")
            : qsTr("The test failed on the hub: %1").arg(page.test.message || page.test.why)
    }
    // Who changed it last.
    Label {
        objectName: "hubAiChanged"
        readonly property var last: page.ai.changes && page.ai.changes.length > 0 ? page.ai.changes[0] : null
        Layout.fillWidth: true
        visible: last !== null
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
        color: theme.colors.muted
        font.pixelSize: 12
        text: last === null ? "" : qsTr("Last changed by %1, %2.").arg(last.computer).arg(new Date(last.at).toLocaleString(Qt.locale(), Locale.ShortFormat))
    }
    HubSeeingSection {
        id: seeing
        Layout.fillWidth: true
        hub: page.hub
        busy: page.busy
        waiting: page.confirm !== null
    }
}
