import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import Omabook

// One row of the AI page: a capability, how it stands (its provider and
// model, or why it can't be used), and, open, what can be chosen for it. The
// registry says why by a code (ADR 0005); the words are here, in the
// person's language, with what to do about it.
ColumnLayout {
    id: row

    // The row as AiCapabilityRows has it (aicapabilityrows.h).
    property var info: ({})
    property bool open: false
    readonly property alias head: head
    readonly property string capability: info.capability || ""
    readonly property var desk: aiAgent.capabilities
    signal toggled()
    signal step(int by)

    spacing: 8

    // A model on its server, or one to download, once its Test found the model
    // missing (#172): only then is the server asked what it has, and it is
    // the server the Test went to, nothing else.
    readonly property QtObject windowSettings: settings
    ModelHelp {
        id: modelHelp
        settings: row.windowSettings
        capability: row.capability
    }
    readonly property string testWhy: info.test && info.test.state === "failed" ? info.test.why || "" : ""
    onTestWhyChanged: if (testWhy === "no-model") modelHelp.look()

    readonly property var titles: ({
        "answers": qsTr("Answers"),
        "quick": qsTr("Quick work"),
        "handwriting": qsTr("Handwriting"),
        "speech-to-text": qsTr("Speech to text"),
        "text-to-speech": qsTr("Text to speech"),
        "embeddings": qsTr("Meaning"),
        "pictures": qsTr("Seeing pictures")
    })
    readonly property var purposes: ({
        "answers": qsTr("What you read from the AI: the companion, catch-ups, questions, and what plugins write."),
        "quick": qsTr("What Omabook reads: books into the knowledge graph, look-ups and series. A small, fast model makes it cheaper, and often faster."),
        "handwriting": qsTr("Reads your handwritten notes into words, with a model that reads pictures."),
        "speech-to-text": qsTr("Turns what you record into words."),
        "text-to-speech": qsTr("Reads books aloud."),
        "embeddings": qsTr("Indexes books by what they mean, so a passage is found by its sense, not only its words."),
        "pictures": qsTr("Looks at a photo and says what is in it, with a model that sees pictures.")
    })
    // What each is used for in Omabook, from the code's own uses (#170).
    readonly property var usedFor: ({
        "answers": qsTr("Used for the companion's answers, catch-ups and who's who, asking about your library, connections between books, Change Omabook, and what plugins write."),
        "quick": qsTr("Used for building the knowledge graph, tidying the library (series and collections), finding a book's details, finding books by a description, the companion's suggested questions, and voice commands Omabook doesn't know itself."),
        "handwriting": qsTr("Used for reading your handwritten notes, the handwriting on a book's pages so that search finds it, and Notebooks' pages."),
        "speech-to-text": qsTr("Used for dictating into a note or a question, voice commands, and writing out recordings."),
        "text-to-speech": qsTr("Used for reading books aloud, reading the companion's answers aloud, and plugins that speak."),
        "embeddings": qsTr("Used for finding passages by what they mean in Find, and plugins that search by meaning."),
        "pictures": qsTr("For reading the books on photos of your shelves, which is still to come: nothing uses it yet.")
    })
    // What goes to the provider, for the warning when it may be hosted.
    readonly property var sent: ({
        "answers": qsTr("Careful: your questions, with the part of the book they are about, then go to someone else's computer, and they can read them."),
        "quick": qsTr("Careful: the books Omabook reads for the knowledge graph then go to someone else's computer, and they can read them."),
        "handwriting": qsTr("Careful: what you write by hand then goes to someone else's computer wherever you choose it, such as for one notebook, and they can read it."),
        "speech-to-text": qsTr("Careful: what you record then goes to someone else's computer wherever you choose it, and they can listen to it."),
        "text-to-speech": qsTr("Careful: the text read aloud then goes to someone else's computer, and they can read it."),
        "embeddings": qsTr("Careful: a book's text then goes to someone else's computer to be indexed, and you are told so first."),
        "pictures": qsTr("Careful: your photos, which may show your home, then go to someone else's computer, and they can look at them.")
    })

    // Why it can't be used, in a few words, for the row itself.
    function whyText(info) {
        switch (info.why) {
        case "ai-off": return qsTr("Off, as the AI is")
        case "no-server": return qsTr("Nothing is set up for it")
        case "hosted-not-allowed": return qsTr("Only a hosted service is set up, and hosted isn't allowed for it")
        case "hosted-not-chosen": return qsTr("Hosted, and not chosen for this")
        case "no-model": return qsTr("The server has no model for it")
        case "not-installed": return qsTr("Not installed")
        case "no-key": return qsTr("A key is needed")
        case "unreachable": return qsTr("It doesn't answer")
        }
        return ""
    }
    // What to do about it.
    function toDo(info) {
        switch (info.why) {
        case "ai-off": return qsTr("Turn on Use AI at the top of this page.")
        case "hosted-not-allowed": return qsTr("Allow a hosted service for it, or choose one of your own.")
        case "hosted-not-chosen": return qsTr("Only where you choose it, such as for one notebook.")
        case "no-model": return qsTr("Choose a model the server has, or add one to it (such as with ollama pull).")
        case "no-key": return qsTr("Give its key below; it is kept in the keyring, never in a file.")
        case "unreachable": return qsTr("Start it, or check its address below.")
        case "not-installed":
            return info.capability === "text-to-speech" ? qsTr("Install Piper with a voice, or speech-dispatcher, or choose a server below.")
                                                        : qsTr("Install it, or choose another below.")
        case "no-server":
            switch (info.capability) {
            case "handwriting": return qsTr("Give the address of a server with a model that reads pictures, such as Ollama with a vision model, or choose a server for answers.")
            case "speech-to-text": return qsTr("Install whisper.cpp with a model, or give a transcription server's address below.")
            case "text-to-speech": return qsTr("Give the server's address below, or choose a voice on this computer.")
            case "embeddings": return qsTr("Run Ollama with nomic-embed-text (ollama pull nomic-embed-text), or give a server's address below.")
            case "pictures": return qsTr("Give the address of a server with a model that sees pictures below, such as Ollama with a vision model, or choose a server for answers.")
            }
            return qsTr("Start Omarchy's local models or Ollama, or choose who answers below.")
        }
        return ""
    }
    // How it stands, in one line.
    readonly property string summary: {
        if (!info.available)
            return whyText(info)
        const parts = [info.provider]
        if (info.model) parts.push(info.model)
        // voxtype gives only the words (#146).
        if (info.timed === false) parts.push(qsTr("no word timestamps"))
        parts.push(info.hosted ? qsTr("someone else's computer") : qsTr("your own computers"))
        // Its first can't be reached: the fallback is in use (#174).
        if (info.fallback) parts.push(qsTr("%1 can't be reached").arg(info.first))
        return parts.filter(part => !!part).join(" · ")
    }

    Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: theme.colors.selection }

    ItemDelegate {
        id: head
        objectName: row.capability + "Row"
        Layout.fillWidth: true
        implicitHeight: Math.max(52, heading.implicitHeight + 16)
        padding: 0
        Keys.onReturnPressed: row.toggled()
        Keys.onEnterPressed: row.toggled()
        Keys.onPressed: (event) => {
            if (event.key === Qt.Key_Down || event.key === Qt.Key_J) { row.step(1); event.accepted = true }
            else if (event.key === Qt.Key_Up || event.key === Qt.Key_K) { row.step(-1); event.accepted = true }
            // T tests it, as its Test button does (#170).
            else if (event.key === Qt.Key_T && rowTest.ready) { rowTest.test(); event.accepted = true }
        }
        onClicked: row.toggled()
        Accessible.name: (row.titles[row.capability] || "") + ": " + row.summary
        background: Rectangle {
            radius: theme.radius
            color: head.visualFocus || head.hovered ? theme.colors.selection : "transparent"
            border.width: head.visualFocus ? 1 : 0
            border.color: theme.foreground
        }
        contentItem: RowLayout {
            spacing: 10
            // Ready, ready on someone else's computer, or not.
            Rectangle {
                Layout.leftMargin: 8
                Layout.rightMargin: 8
                implicitWidth: 10
                implicitHeight: 10
                radius: 5
                color: !row.info.available ? theme.colors.muted : row.info.hosted ? theme.colors.orange : theme.accent
            }
            ColumnLayout {
                id: heading
                Layout.fillWidth: true
                Layout.rightMargin: 8
                spacing: 2
                Label {
                    Layout.fillWidth: true
                    text: row.titles[row.capability] || row.capability
                    font.bold: true
                    wrapMode: Text.Wrap
                }
                Label {
                    objectName: row.capability + "Summary"
                    Layout.fillWidth: true
                    text: row.summary
                    color: row.info.available ? theme.colors.muted : theme.colors.orange
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }
                Label {
                    objectName: row.capability + "UsedFor"
                    Layout.fillWidth: true
                    text: row.usedFor[row.capability] || ""
                    color: theme.colors.muted
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }
            }
        }
    }

    // What the row opens to.
    ColumnLayout {
        visible: row.open
        Layout.fillWidth: true
        Layout.leftMargin: 8
        Layout.rightMargin: 8
        spacing: 8

        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: theme.colors.muted
            text: row.purposes[row.capability] || ""
        }
        // Why not, and what to do: the registry's own words name the provider.
        Label {
            objectName: row.capability + "Why"
            Layout.fillWidth: true
            visible: !row.info.available && text !== ""
            wrapMode: Text.Wrap
            text: [row.info.message, row.toDo(row.info)].filter(part => !!part).join(" ")
        }
        // Its model, when the server hasn't it: one there that can, or one to download (#172).
        ModelOffer {
            id: offer
            Layout.fillWidth: true
            name: row.capability + "Offer"
            help: modelHelp
            onFound: rowTest.test()
        }
        // A model beyond what its server has, found on Ollama's library or Hugging Face, then tested once (#175).
        ModelFinder {
            Layout.fillWidth: true
            visible: !offer.visible && row.capability !== ""
            capability: row.capability
            onChosen: rowTest.test()
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            visible: allow.visible || install.visible
            AppButton {
                id: allow
                objectName: row.capability + "Allow"
                visible: row.info.why === "hosted-not-allowed"
                text: qsTr("Allow Hosted")
                onClicked: row.desk.allowHosted(row.capability, true)
            }
            // Omarchy can install a voice (#156).
            AppButton {
                id: install
                objectName: row.capability + "Install"
                visible: row.capability === "text-to-speech" && !row.info.available && reader.readAloud.installable
                text: qsTr("Install a voice…")
                onClicked: reader.readAloud.offerInstall()
            }
            Item { Layout.fillWidth: true }
        }

        // One small real request through what the row uses, and what came back (#170).
        AiCapabilityTest {
            id: rowTest
            Layout.fillWidth: true
            info: row.info
        }

        // What writes out recordings, and voxtype to install on Omarchy (#146).
        // Each part of one capability only is made in its row alone, so that
        // its names are found once.
        Loader {
            Layout.fillWidth: true
            active: row.capability === "speech-to-text"
            visible: active
            sourceComponent: ColumnLayout {
                spacing: 8
                Label {
                    objectName: "speechHeardBy"
                    Layout.fillWidth: true
                    visible: text !== ""
                    wrapMode: Text.Wrap
                    color: theme.colors.muted
                    text: backend.speech.installing ? qsTr("Installing voxtype in the terminal that opened. Once it is closed, Omabook looks for it again.")
                          : backend.speech.heardBy === "" ? ""
                          : backend.speech.timed ? qsTr("Recordings are written out by %1, each word with its moment.").arg(backend.speech.heardBy)
                          : qsTr("Recordings are written out by %1, which doesn't give each word its moment; whisper.cpp or a transcription server does.").arg(backend.speech.heardBy)
                }
                AppButton {
                    objectName: "speechInstall"
                    visible: backend.speech.installable && !backend.speech.installing
                    text: qsTr("Install voxtype…")
                    onClicked: backend.speech.install()
                }
                // Dictating into a note (#148): voxtype's own dictation, which types what is said.
                CheckBox {
                    objectName: "dictateWithVoxtype"
                    Layout.fillWidth: true
                    visible: backend.dictation.voxtypeFound
                    text: qsTr("Dictate with voxtype's own dictation")
                    checked: backend.dictation.withVoxtype
                    onToggled: backend.dictation.withVoxtype = checked
                }
            }
        }

        // The provider: a choice where there is more than one.
        AiProviderChoice {
            Layout.fillWidth: true
            info: row.info
        }
        // Gemini's key, wherever Gemini is chosen (#145), and OpenAI's for its voices (#147).
        ApiKey {
            Layout.fillWidth: true
            visible: row.info.chosen === "gemini" || (row.capability === "text-to-speech" && row.info.chosen === "openai")
            provider: row.info.chosen === "openai" ? "openai" : "gemini"
            info: row.info
        }
        // The voice, its pace and a sentence to hear it by (#147).
        Loader {
            Layout.fillWidth: true
            active: row.capability === "text-to-speech" && !!row.info.available
            visible: active
            sourceComponent: VoiceSetup { info: row.info }
        }

        // Its set-up: the AI's own for answers and quick work, else a server's.
        Loader {
            Layout.fillWidth: true
            active: row.capability === "answers"
            visible: active
            sourceComponent: AiAnswersSetup {}
        }
        Loader {
            Layout.fillWidth: true
            active: row.capability === "quick"
            visible: active && aiAgent.available
            sourceComponent: ModelPicker {
                tier: "quick"
                label: qsTr("Model")
            }
        }
        AiServerSetup {
            Layout.fillWidth: true
            visible: row.capability !== "answers" && row.capability !== "quick"
            info: row.info
        }
        Loader {
            Layout.fillWidth: true
            active: row.capability === "embeddings"
            visible: active
            sourceComponent: CheckBox {
                objectName: "meaningAll"
                text: qsTr("Index every book by its meaning, not only those I ask for")
                checked: settings.meaningAll
                onToggled: settings.meaningAll = checked
            }
        }

        // What it uses when its first can't be reached (#174).
        AiFallbackSetup {
            Layout.fillWidth: true
            info: row.info
        }

        // Whether it may go to someone else's computer: for this one alone.
        CheckBox {
            objectName: row.capability + "Hosted"
            Layout.fillWidth: true
            text: qsTr("May use a hosted service")
            checked: !!row.info.hostedAllowed
            onToggled: row.desk.allowHosted(row.capability, checked)
        }
        Label {
            objectName: row.capability + "HostedNote"
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: row.info.hostedAllowed ? theme.colors.orange : theme.colors.muted
            text: row.info.hostedAllowed ? (row.sent[row.capability] || "")
                                         : qsTr("A hosted service is someone else's computer. Without it, only this computer and your tailnet, or an address you marked as your own.")
        }
    }
}
