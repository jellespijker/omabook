import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// The spots paper copies stand in, put right (#397): one chosen, then
// renamed, moved with everything in it into another spot or to the top, or
// removed, what stood in it going to the spot above. Reached from a copy's
// dialog, where spots are chosen; each change is written at once, and said
// under the buttons, so that a screen reader hears it too.
AppPopup {
    id: dialog
    objectName: "spotsManager"
    widest: 520
    closePolicy: Popup.CloseOnEscape
    // Why the last change was not made, or what it did, in the window's words.
    property string problem: ""
    property string said: ""
    // While a removal waits to be confirmed.
    property bool removing: false
    // The spots there are, each its "id", "path", "name" and "parent"; and
    // where the chosen one can go: "At the top" first, then every spot not
    // inside it.
    property var choices: []
    property var places: []
    readonly property var chosen: which.currentIndex >= 0 && which.currentIndex < choices.length ? choices[which.currentIndex] : null

    // Opened on the spot `id`, or the first when it names none.
    function show(id) {
        problem = ""
        said = ""
        offer(id)
        open()
        which.forceActiveFocus()
    }
    function offer(id) {
        removing = false
        choices = backend.copies.spots()
        which.currentIndex = choices.length > 0 ? Math.max(0, which.indexOfValue(id)) : -1
        pick()
    }
    // The chosen spot's name and the spot it is in, ready to be changed.
    function pick() {
        removing = false
        name.text = chosen ? chosen.name : ""
        places = [{ id: "", path: qsTr("At the top") }].concat(chosen ? backend.copies.spots(chosen.id) : [])
        inside.currentIndex = chosen ? Math.max(0, inside.indexOfValue(chosen.parent)) : 0
    }
    // What a change answered; the spots read again, the same one chosen.
    function done(answer, id) {
        problem = answer.problem || ""
        said = answer.said || ""
        if (problem === "")
            offer(id)
    }
    function rename() { if (chosen) done(backend.copies.renameSpot(chosen.id, name.text), chosen.id) }
    function move() { if (chosen) done(backend.copies.moveSpot(chosen.id, inside.currentValue || ""), chosen.id) }
    function remove() { if (chosen) done(backend.copies.removeSpot(chosen.id), chosen.parent) }

    DialogBody {
        Label {
            Layout.fillWidth: true
            text: qsTr("Spots")
            font.pixelSize: 18
            font.bold: true
            wrapMode: Text.Wrap
        }
        Label {
            Layout.fillWidth: true
            text: dialog.choices.length > 0
                  ? qsTr("Rename a spot, or move it with every spot and copy in it. Removing a spot removes no copy: what stood in it goes to the spot above it.")
                  : qsTr("There are no spots yet. Add one where a copy is changed.")
            color: theme.colors.muted
            wrapMode: Text.Wrap
        }
        ComboBox {
            id: which
            objectName: "spotsChoice"
            visible: dialog.choices.length > 0
            Layout.fillWidth: true
            Material.roundedScale: theme.radius
            model: dialog.choices
            textRole: "path"
            valueRole: "id"
            Accessible.name: qsTr("Spot")
            onActivated: {
                dialog.problem = ""
                dialog.said = ""
                dialog.pick()
            }
        }
        RowLayout {
            visible: dialog.chosen !== null
            Layout.fillWidth: true
            spacing: 8
            TextField {
                id: name
                objectName: "spotsName"
                Layout.fillWidth: true
                Material.roundedScale: theme.radius
                placeholderText: qsTr("Name")
                Accessible.name: qsTr("Name of the spot")
                onAccepted: dialog.rename()
                onTextEdited: dialog.problem = ""
            }
            AppButton {
                objectName: "spotsRename"
                text: qsTr("Rename")
                enabled: dialog.chosen !== null && name.text.trim() !== "" && name.text !== dialog.chosen.name
                onClicked: dialog.rename()
            }
        }
        Label {
            visible: dialog.chosen !== null
            Layout.fillWidth: true
            Layout.topMargin: 6
            text: qsTr("Inside")
            color: theme.colors.muted
            font.pixelSize: 12
            wrapMode: Text.Wrap
        }
        RowLayout {
            visible: dialog.chosen !== null
            Layout.fillWidth: true
            spacing: 8
            ComboBox {
                id: inside
                objectName: "spotsInside"
                Layout.fillWidth: true
                Material.roundedScale: theme.radius
                model: dialog.places
                textRole: "path"
                valueRole: "id"
                Accessible.name: qsTr("Inside which spot")
                onActivated: dialog.problem = ""
            }
            AppButton {
                objectName: "spotsMove"
                text: qsTr("Move")
                enabled: dialog.chosen !== null && (inside.currentValue || "") !== dialog.chosen.parent
                onClicked: dialog.move()
            }
        }
        noted: dialog.problem !== "" || dialog.said !== "" || dialog.removing
        notes: [
            Label {
                objectName: "spotsRemoving"
                visible: dialog.removing && dialog.chosen !== null
                Layout.fillWidth: true
                // "Remove Study › Left cabinet? What stands in it goes to Study."
                text: !dialog.chosen ? ""
                      : dialog.chosen.parent === "" ? qsTr("Remove %1? What stands in it goes to no spot, and the spots in it to the top.").arg(dialog.chosen.path)
                      : qsTr("Remove %1? What stands in it goes to the spot above it.").arg(dialog.chosen.path)
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
            },
            Label {
                objectName: "spotsProblem"
                visible: dialog.problem !== ""
                Layout.fillWidth: true
                text: dialog.problem
                color: theme.colors.orange
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                Accessible.role: Accessible.AlertMessage
            },
            Label {
                objectName: "spotsSaid"
                visible: dialog.said !== "" && dialog.problem === ""
                Layout.fillWidth: true
                text: dialog.said
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                Accessible.role: Accessible.AlertMessage
            }
        ]
        actions: [
            AppButton {
                objectName: "spotsRemove"
                visible: dialog.chosen !== null && !dialog.removing
                text: qsTr("Remove Spot…")
                onClicked: dialog.removing = true
            },
            AppButton {
                objectName: "spotsRemoveConfirm"
                visible: dialog.removing
                text: qsTr("Remove")
                primary: true
                onClicked: dialog.remove()
            },
            AppButton {
                objectName: "spotsClose"
                text: dialog.removing ? qsTr("Cancel") : qsTr("Close")
                primary: !dialog.removing
                onClicked: {
                    if (dialog.removing)
                        dialog.removing = false
                    else
                        dialog.close()
                }
            }
        ]
    }
}
