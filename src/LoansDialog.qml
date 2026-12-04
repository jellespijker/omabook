import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import Omabook

// Every loan of the library (#378), a line each: the book, which copy when it
// has more than one, who borrowed it, when, where, when it is due back and
// when it came back. It opens on the loans still out; a switch adds the ones
// that ended. A heading sorts by its column, as the shelf's list does; one
// borrower can be shown alone, and renamed. The line chosen goes to its book
// on the shelf (pressed twice, or Enter), and its loan is taken back or put
// right from the buttons under the list (#411). Every rule is the loans
// module's (LoansView); this only shows it.
AppPopup {
    id: dialog
    objectName: "loansView"
    widest: 1040
    tallest: 760
    closePolicy: Popup.CloseOnEscape

    // Each column, its width (the book takes what is left) and how much it
    // matters: 1 is the last to go when the window is narrow.
    readonly property var allColumns: [
        { key: "book", name: qsTr("Book"), width: 0, rank: 0 },
        { key: "copy", name: qsTr("Which copy"), width: 110, rank: 6 },
        { key: "borrower", name: qsTr("Lent to"), width: 170, rank: 1 },
        { key: "lent", name: qsTr("Lent on"), width: 104, rank: 2 },
        { key: "where", name: qsTr("Where"), width: 150, rank: 5 },
        { key: "due", name: qsTr("Due back"), width: 170, rank: 3 },
        { key: "returned", name: qsTr("Returned"), width: 150, rank: 4 }
    ]
    readonly property real bookFloor: 160
    // The columns that fit beside the book, least first to go; Returned only
    // while the ended loans are shown, as none of the others has a day there,
    // and the copy only while a loan shown is of a book with more than one.
    readonly property var columns: {
        let rest = list.width - bookFloor
        const kept = {}
        for (const column of allColumns.slice().sort((a, b) => a.rank - b.rank)) {
            if (column.key === "returned" && !loans.ended || column.key === "copy" && !loans.copies)
                continue
            if (column.rank > 0 && rest < column.width)
                break
            rest -= column.width
            kept[column.key] = true
        }
        return allColumns.filter(column => kept[column.key])
    }
    readonly property real bookWidth: {
        let rest = list.width
        for (const column of columns)
            rest -= column.width
        return Math.max(80, rest)
    }
    property bool renaming: false
    property string problem: ""
    // The line chosen, which the buttons under the list act on.
    readonly property var chosen: list.currentItem

    function show() {
        endedToo.checked = false
        loans.borrower = ""
        loans.refresh()
        renaming = false
        problem = ""
        open()
        list.currentIndex = 0
        list.forceActiveFocus()
    }
    // The loan's book, selected on the shelf.
    function goTo(bookId) {
        if (!(bookId > 0))
            return
        close()
        win.selectOnShelf(bookId)
    }
    function rename() {
        if (renameTo.text.trim() === "")
            return
        problem = loans.renameBorrower(loans.borrower, renameTo.text)
        if (problem === "")
            renaming = false
    }
    // What a cell of a line says.
    function cell(line, key) {
        if (key === "book") return line.title !== "" ? line.title : qsTr("A book no longer in the library")
        if (key === "copy") return line.copy === 0 ? "" : loanWords.copyName({here: line.copy > 0, name: line.copyName})
        if (key === "borrower") return line.borrower
        if (key === "lent") return loanWords.day(line.lent)
        if (key === "where") return line.note
        if (key === "due") return line.overdue ? qsTr("Overdue · due %1").arg(loanWords.day(line.due)) : loanWords.day(line.due)
        if (key === "returned")
            return line.end === "returned" ? loanWords.day(line.ended)
                 : line.end === "written_off" ? qsTr("Not coming back · %1").arg(loanWords.day(line.ended)) : ""
        return ""
    }

    LoansView { id: loans; source: backend; day: backend.lending.today }
    LoanWords { id: loanWords }
    // The borrower shown alone, chosen in the list of names whatever changed it.
    Connections {
        target: loans
        function onAskedChanged() { who.currentIndex = Qt.binding(() => loans.borrower === "" ? 0 : loans.borrowers.indexOf(loans.borrower) + 1) }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 12
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        RowLayout {
            Layout.fillWidth: true
            spacing: 12
            Label {
                Layout.fillWidth: true
                text: qsTr("Loans")
                font.pixelSize: 18
                font.bold: true
                elide: Text.ElideRight
            }
            Switch {
                id: endedToo
                objectName: "loansEnded"
                text: qsTr("Ended loans too")
                // Room for a finger, as the other switches have.
                Layout.minimumHeight: 40
                focusPolicy: Qt.NoFocus
                onCheckedChanged: loans.ended = checked
            }
        }
        // One borrower alone, and renaming them.
        Flow {
            Layout.fillWidth: true
            spacing: 8
            visible: loans.borrowers.length > 0
            ComboBox {
                id: who
                objectName: "loansBorrower"
                width: Math.min(280, parent.width)
                model: [qsTr("Everyone")].concat(loans.borrowers)
                currentIndex: loans.borrower === "" ? 0 : loans.borrowers.indexOf(loans.borrower) + 1
                Material.roundedScale: theme.radius
                Accessible.name: qsTr("Lent to")
                onActivated: index => {
                    dialog.renaming = false
                    dialog.problem = ""
                    loans.borrower = index > 0 ? loans.borrowers[index - 1] : ""
                }
            }
            AppButton {
                objectName: "loansRename"
                visible: loans.borrower !== "" && !dialog.renaming
                text: qsTr("Rename")
                onClicked: {
                    renameTo.text = loans.borrower
                    dialog.problem = ""
                    dialog.renaming = true
                    renameTo.forceActiveFocus()
                }
            }
            TextField {
                id: renameTo
                objectName: "loansRenameTo"
                visible: dialog.renaming
                width: Math.min(280, parent.width)
                placeholderText: qsTr("New name")
                Material.roundedScale: theme.radius
                onAccepted: dialog.rename()
            }
            AppButton {
                objectName: "loansRenameConfirm"
                visible: dialog.renaming
                primary: true
                enabled: renameTo.text.trim() !== ""
                text: qsTr("Rename")
                onClicked: dialog.rename()
            }
            AppButton {
                visible: dialog.renaming
                text: qsTr("Cancel")
                onClicked: dialog.renaming = false
            }
        }
        Label {
            objectName: "loansProblem"
            Layout.fillWidth: true
            visible: dialog.problem !== ""
            text: dialog.problem
            textFormat: Text.PlainText
            color: theme.colors.orange
            wrapMode: Text.Wrap
        }

        Row {
            id: headings
            Layout.fillWidth: true
            Layout.preferredHeight: win.touch ? 44 : 32
            Repeater {
                model: dialog.columns
                delegate: AbstractButton {
                    id: heading
                    required property var modelData
                    readonly property bool sorted: loans.sort === modelData.key
                    objectName: "loansHeading-" + modelData.key
                    width: modelData.width || dialog.bookWidth
                    height: headings.height
                    focusPolicy: Qt.NoFocus
                    text: modelData.name
                    onClicked: loans.sortBy(modelData.key)
                    contentItem: Row {
                        spacing: 4
                        leftPadding: 8
                        Label {
                            anchors.verticalCenter: parent.verticalCenter
                            width: Math.min(implicitWidth, heading.width - 16 - (heading.sorted ? 16 : 0))
                            elide: Text.ElideRight
                            text: heading.text
                            font.pixelSize: 12
                            font.bold: heading.sorted
                            color: heading.sorted ? theme.foreground : theme.colors.muted
                        }
                        Glyph {
                            visible: heading.sorted
                            anchors.verticalCenter: parent.verticalCenter
                            size: 12
                            name: loans.descending ? "down" : "up"
                        }
                    }
                    background: null
                }
            }
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.topMargin: -12
            implicitHeight: 1
            color: theme.colors.selection
        }
        Label {
            objectName: "loansNone"
            Layout.fillWidth: true
            visible: loans.count === 0
            text: loans.borrower !== "" ? qsTr("Nothing is lent to %1 now.").arg(loans.borrower)
                  : loans.ended ? qsTr("Nothing was ever lent.") : qsTr("Nothing is lent out.")
            textFormat: Text.PlainText
            color: theme.colors.muted
            wrapMode: Text.Wrap
        }
        ListView {
            id: list
            objectName: "loansList"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: loans
            keyNavigationEnabled: true
            highlightMoveDuration: 0
            ScrollBar.vertical: ScrollBar {}
            Keys.onReturnPressed: if (currentItem) dialog.goTo(currentItem.bookId)
            Keys.onEnterPressed: if (currentItem) dialog.goTo(currentItem.bookId)
            // A line taken back, put right or removed elsewhere: the view is read again, and the choice kept in range.
            onCountChanged: currentIndex = Math.min(Math.max(0, currentIndex), count - 1)

            delegate: AbstractButton {
                id: line
                objectName: "loanRow"
                required property int index
                required property var loanId
                required property var bookId
                required property string title
                required property int copy
                required property string copyName
                required property string borrower
                required property string lent
                required property string note
                required property string due
                required property bool overdue
                required property string end
                required property string ended
                width: list.width
                height: win.touch ? 44 : 32
                focusPolicy: Qt.NoFocus
                Accessible.name: dialog.columns.map(column => dialog.cell(line, column.key)).filter(text => text !== "").join(", ")
                onClicked: list.currentIndex = line.index
                onDoubleClicked: dialog.goTo(line.bookId)
                background: Rectangle {
                    radius: Math.min(4, theme.radius)
                    color: line.ListView.isCurrentItem || line.hovered ? theme.colors.selection : "transparent"
                }
                contentItem: Row {
                    Repeater {
                        model: dialog.columns
                        delegate: Label {
                            required property var modelData
                            objectName: "loanCell-" + modelData.key
                            width: modelData.width || dialog.bookWidth
                            height: line.height
                            leftPadding: 8
                            rightPadding: 8
                            verticalAlignment: Text.AlignVCenter
                            horizontalAlignment: Text.AlignLeft
                            text: {
                                translator.language
                                return dialog.cell(line, modelData.key)
                            }
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            font.pixelSize: 13
                            font.features: { "tnum": 1 }
                            font.bold: modelData.key === "book"
                            // Overdue said in words, and in the warning colour besides.
                            color: modelData.key === "due" && line.overdue ? theme.colors.orange
                                 : modelData.key === "book" ? theme.foreground : Qt.alpha(theme.foreground, 0.7)
                        }
                    }
                }
            }
        }
        // What is done with the line chosen, then Close: one row of buttons
        // that wraps, rather than a row of its own over Close's, so that in
        // a low window and a language of longer words the list keeps room
        // and Close stays in the dialog (#417).
        DialogActions {
            AppButton {
                objectName: "loansGoTo"
                visible: loans.count > 0
                enabled: !!dialog.chosen && dialog.chosen.bookId > 0
                text: qsTr("Go to the book")
                focusPolicy: Qt.NoFocus
                onClicked: dialog.goTo(dialog.chosen.bookId)
            }
            AppButton {
                objectName: "loansTakeBack"
                visible: loans.count > 0
                enabled: !!dialog.chosen && dialog.chosen.end === "open" && dialog.chosen.bookId > 0
                         && loanActions.canTakeBack(dialog.chosen.bookId)
                text: qsTr("Returned")
                focusPolicy: Qt.NoFocus
                onClicked: loanActions.takeBack(dialog.chosen.bookId, dialog.chosen.loanId)
            }
            AppButton {
                objectName: "loansCorrect"
                visible: loans.count > 0
                enabled: !!dialog.chosen
                text: qsTr("Correct…")
                focusPolicy: Qt.NoFocus
                onClicked: loanActions.correct(dialog.chosen.loanId)
            }
            AppButton { objectName: "loansClose"; text: qsTr("Close"); onClicked: dialog.close() }
        }
    }
}
