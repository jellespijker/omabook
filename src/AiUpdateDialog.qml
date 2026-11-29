import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Bringing books up to date with newer AI features (#318): which books are
// behind and what they would gain, what it would send before anything is
// sent, and the work itself, which can be stopped between requests and goes
// on where it stopped.
AppPopup {
    id: dialog
    objectName: "aiUpdate"
    widest: 560
    // The work goes on with the dialog closed; only Escape and Close close it.
    closePolicy: Popup.CloseOnEscape

    readonly property var updates: backend.aiUpdates
    readonly property var choices: ["selected", "shown", "behind"]
    property var selectedId: 0

    // For one book when it is named, else for every book that is behind.
    function show(id) {
        selectedId = id
        which.currentIndex = id > 0 ? 0 : 2
        open()
        updates.look()
        reconsider()
        which.forceActiveFocus()
    }
    function reconsider() { if (!updates.busy) updates.consider(choices[which.currentIndex], selectedId) }

    contentItem: ScrollView {
        id: scroller
        clip: true
        contentWidth: availableWidth

        ColumnLayout {
            width: scroller.availableWidth
            spacing: 12
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Label {
                Layout.fillWidth: true
                text: qsTr("Bring books up to date")
                font.pixelSize: 18
                font.bold: true
                wrapMode: Text.Wrap
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: theme.colors.muted
                text: qsTr("AI features learn new things. The model for quick work reads these books again where needed, no further than you have read. What you added, changed, merged or removed by hand stays as it is.")
            }
            ComboBox {
                id: which
                objectName: "aiUpdateWhich"
                Layout.fillWidth: true
                enabled: !dialog.updates.busy
                Material.roundedScale: theme.radius
                model: [qsTr("The selected book"), qsTr("The books the shelf shows now"), qsTr("All books that are behind")]
                onActivated: dialog.reconsider()
            }
            Label {
                Layout.fillWidth: true
                visible: dialog.updates.behind.length > 0
                color: theme.colors.muted
                font.pixelSize: 12
                text: qsTr("%Ln books are behind.", "", dialog.updates.behind.length)
                wrapMode: Text.Wrap
            }
            // What these books would gain.
            Repeater {
                model: dialog.updates.busy ? [] : (dialog.updates.plan.gains || [])
                Label {
                    required property string modelData
                    objectName: "aiUpdateGain"
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: "• " + modelData
                    textFormat: Text.PlainText
                }
            }
            // What it would send, or how it is going, or how it went.
            Label {
                objectName: "aiUpdateState"
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: {
                    translator.language
                    const updates = dialog.updates
                    if (updates.busy)
                        return qsTr("Book %1 of %2: %3. %Ln requests so far.", "", updates.progress.requests || 0)
                            .arg(updates.progress.index).arg(updates.progress.total).arg(updates.progress.title || "…")
                    if (updates.summary.books !== undefined)
                        return (updates.summary.stopped ? qsTr("Stopped. Start again to go on where it stopped.") + " " : "")
                            + qsTr("%Ln books worked on: %1 events dated, %2 connections, %3 chapters described.", "", updates.summary.books)
                                  .arg(updates.summary.times).arg(updates.summary.connections).arg(updates.summary.chapters)
                    if (updates.planning)
                        return qsTr("Looking at the books…")
                    if (!updates.plan.books)
                        return qsTr("There is nothing to bring up to date for these books.")
                    return qsTr("%Ln books, in %1 requests to the AI: about %2 tokens.", "", updates.plan.books)
                        .arg(updates.plan.requests).arg(Number(updates.plan.tokens).toLocaleString(Qt.locale(), 'f', 0))
                        + (aiAgent.quickModel !== "" ? " " + qsTr("The reading is done by %1.").arg(aiAgent.quickModel) : "")
                }
            }
            Thinking {
                active: dialog.updates.busy || dialog.updates.planning
                text: dialog.updates.planning ? qsTr("Looking at the books…") : qsTr("Reading and noting…")
            }
            ProgressBar {
                Layout.fillWidth: true
                visible: dialog.updates.busy
                from: 0
                to: Math.max(1, dialog.updates.plan.requests || 1)
                value: dialog.updates.progress.requests || 0
                indeterminate: !dialog.updates.plan.requests
            }
            // The books left out, and why, so none is left out in silence.
            Repeater {
                model: dialog.updates.busy ? [] : (dialog.updates.plan.skipped || []).slice(0, 6)
                Label {
                    required property var modelData
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    font.pixelSize: 12
                    color: theme.colors.muted
                    text: modelData.title + ": " + modelData.why
                }
            }
            Label {
                Layout.fillWidth: true
                visible: !dialog.updates.busy && (dialog.updates.plan.skipped || []).length > 6
                font.pixelSize: 12
                color: theme.colors.muted
                text: qsTr("…and %Ln more left out.", "", (dialog.updates.plan.skipped || []).length - 6)
            }
            Repeater {
                model: dialog.updates.summary.problems || []
                Label {
                    required property string modelData
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    font.pixelSize: 12
                    color: theme.colors.orange
                    text: modelData
                    textFormat: Text.PlainText
                }
            }
            DialogActions {
                AppButton { text: qsTr("Close"); onClicked: dialog.close() }
                AppButton {
                    objectName: "aiUpdateStop"
                    visible: dialog.updates.busy
                    text: qsTr("Stop")
                    onClicked: dialog.updates.stop()
                }
                AppButton {
                    objectName: "aiUpdateStart"
                    visible: !dialog.updates.busy
                    primary: true
                    enabled: !dialog.updates.planning && (dialog.updates.plan.books || 0) > 0
                    text: qsTr("Update")
                    onClicked: dialog.updates.start()
                }
            }
        }
    }
}
