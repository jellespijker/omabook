import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// One paper copy's library card (#377), as an old lending library kept one in
// the book's pocket: the copy's name at the top, then a ruled row per loan,
// who had it and the day it went out and came back, stamped. An overdue loan
// is stamped in red, one written off NOT RETURNED. The card is the same in
// every theme: its stock, its rules and its inks are its own, all of them
// here, below; the words are text in the desktop's monospace, so that a
// screen reader reads them and no font is bundled. A row is pressed to put
// its loan right or take it out of the history (#411). Under it, lending the
// copy, and taking back or writing off (#407) each loan it has open, with the
// dialogs the details have (LoanActions).
ColumnLayout {
    id: card
    objectName: "libraryCard"
    // A card of backend.lending.cards(book), the book it is of, and its name.
    property var card: ({})
    property var bookId: 0
    property string name: ""
    spacing: 6

    // The card's own colours, in every theme.
    readonly property color color: "#f3ead3"   // the stock
    readonly property color edge: "#d6c7a1"    // its cut edge
    readonly property color rule: "#a9bfd6"    // the ruled rows, a faded blue
    readonly property color margin: "#c97a6c"  // the red rule under the heading
    readonly property color ink: "#2b2823"     // what is written
    readonly property color faint: "#6b624f"   // what is printed small
    readonly property color stampInk: "#2e4d8c"
    readonly property color stampRed: "#b3261e"

    readonly property var loans: card.card.loans || []
    // At home to lend, or out and still in the library to take back: each
    // loan it has open, more than one when two computers each lent it.
    readonly property bool lendable: card.card.home === true
    readonly property var open: card.card.here === true ? loans.filter(loan => loan.end === "open") : []
    // At least three rows, ruled, as an unused card has them.
    readonly property int rows: Math.max(3, loans.length)

    Accessible.role: Accessible.Grouping
    Accessible.name: qsTr("Library card: %1").arg(card.name)

    LoanWords { id: loanWords }
    FontMetrics { id: metrics; font.family: "monospace"; font.pixelSize: 12 }

    // A day, stamped: real text, set a little crooked in a ruled box.
    component Stamp: Item {
        id: stamp
        property alias text: words.text
        property bool red: false
        property string said: ""
        property real tilt: -2
        implicitWidth: words.implicitWidth + 10
        implicitHeight: words.implicitHeight + 6
        Rectangle {
            anchors.centerIn: parent
            width: Math.min(parent.width - 8, words.implicitWidth + 10) // room for the tilt
            height: words.implicitHeight + 6
            rotation: stamp.tilt
            color: "transparent"
            radius: 3
            border.width: 1.5
            border.color: stamp.red ? card.stampRed : card.stampInk
            opacity: 0.9
            Label {
                id: words
                objectName: "cardStamp"
                readonly property bool red: stamp.red
                anchors.centerIn: parent
                width: Math.min(implicitWidth, stamp.width - 18)
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                font.family: "monospace"
                font.pixelSize: 11
                font.bold: true
                font.letterSpacing: 0.5
                color: stamp.red ? card.stampRed : card.stampInk
                Accessible.role: Accessible.StaticText
                Accessible.name: stamp.said
            }
        }
    }
    component Heading: Label {
        font.family: "monospace"
        font.pixelSize: 10
        font.capitalization: Font.AllUppercase
        font.letterSpacing: 1
        color: card.faint
        elide: Text.ElideRight
    }

    Rectangle {
        id: paper
        Layout.fillWidth: true
        implicitHeight: sheet.implicitHeight + 24
        color: card.color
        radius: 3
        border.color: card.edge

        ColumnLayout {
            id: sheet
            anchors.fill: parent
            anchors.margins: 12
            spacing: 0
            // The columns: who, then the two stamps, the way back a little wider.
            readonly property real lentWidth: Math.max(metrics.advanceWidth("00/00/0000") + 12, width * 0.26)
            readonly property real backWidth: Math.max(metrics.advanceWidth("00/00/0000") + 12, width * 0.32)

            Label {
                objectName: "cardName"
                Layout.fillWidth: true
                text: card.name
                textFormat: Text.PlainText
                font.family: "monospace"
                font.pixelSize: 15
                font.bold: true
                color: card.ink
                wrapMode: Text.Wrap
            }
            // The double red rule under a card's heading.
            Rectangle { Layout.fillWidth: true; Layout.topMargin: 6; implicitHeight: 1; color: card.margin }
            Rectangle { Layout.fillWidth: true; Layout.topMargin: 2; implicitHeight: 1; color: card.margin }
            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 6
                Layout.bottomMargin: 2
                spacing: 0
                Heading { Layout.fillWidth: true; text: qsTr("Borrower") }
                Heading { Layout.preferredWidth: sheet.lentWidth; horizontalAlignment: Text.AlignHCenter; text: qsTr("Lent") }
                Heading { Layout.preferredWidth: sheet.backWidth; horizontalAlignment: Text.AlignHCenter; text: qsTr("Returned") }
            }
            Repeater {
                model: card.rows
                AbstractButton {
                    id: row
                    required property int index
                    readonly property var loan: card.loans[index] || null
                    readonly property string lent: loan ? loanWords.day(loan.lent) : ""
                    readonly property string due: loan ? loanWords.day(loan.due) : ""
                    readonly property string ended: loan ? loanWords.day(loan.ended) : ""
                    readonly property string who: !loan ? "" : loan.note ? qsTr("%1, %2").arg(loan.borrower).arg(loan.note) : loan.borrower
                    // A row as a screen reader says it.
                    readonly property string said: !loan ? ""
                        : loan.end === "returned" ? qsTr("%1: lent on %2, returned on %3").arg(who).arg(lent).arg(ended)
                        : loan.end === "written_off" ? qsTr("%1: lent on %2, not returned").arg(who).arg(lent)
                        : loan.overdue ? qsTr("%1: lent on %2, overdue, due back on %3").arg(who).arg(lent).arg(due)
                        : loan.due ? qsTr("%1: lent on %2, due back on %3").arg(who).arg(lent).arg(due)
                        : qsTr("%1: lent on %2, still out").arg(who).arg(lent)
                    // The stamps are a little crooked, and not all the same way.
                    readonly property var tilts: [-2.5, 1.5, -1, 2.5, -2, 1]
                    objectName: loan ? "cardRow" : "cardBlank"
                    Layout.fillWidth: true
                    implicitHeight: Math.max(38, line.implicitHeight + 12)
                    enabled: !!loan
                    hoverEnabled: true
                    focusPolicy: Qt.NoFocus
                    Accessible.role: Accessible.ListItem
                    Accessible.name: said
                    Accessible.description: loan ? qsTr("Press to correct or remove this loan") : ""
                    Accessible.ignored: !loan
                    onClicked: loanActions.correct(row.loan.id)
                    background: Rectangle { color: row.hovered ? Qt.alpha(card.rule, 0.25) : "transparent" }

                    RowLayout {
                        id: line
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 0
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            spacing: 0
                            Label {
                                objectName: "cardBorrower"
                                Layout.fillWidth: true
                                visible: !!row.loan
                                text: row.loan ? row.loan.borrower : ""
                                textFormat: Text.PlainText
                                font.family: "monospace"
                                font.pixelSize: 13
                                color: card.ink
                                wrapMode: Text.Wrap
                                Accessible.ignored: true
                            }
                            Label {
                                objectName: "cardNote"
                                Layout.fillWidth: true
                                visible: !!row.loan && !!row.loan.note
                                text: row.loan ? row.loan.note : ""
                                textFormat: Text.PlainText
                                font.family: "monospace"
                                font.pixelSize: 11
                                font.italic: true
                                color: card.faint
                                wrapMode: Text.Wrap
                                Accessible.ignored: true
                            }
                        }
                        Item {
                            Layout.preferredWidth: sheet.lentWidth
                            implicitHeight: lentStamp.implicitHeight
                            Stamp {
                                id: lentStamp
                                anchors.fill: parent
                                visible: !!row.loan
                                text: row.lent
                                said: qsTr("Lent on %1").arg(row.lent)
                                tilt: row.tilts[row.index % row.tilts.length]
                            }
                        }
                        Item {
                            Layout.preferredWidth: sheet.backWidth
                            implicitHeight: Math.max(backStamp.visible ? backStamp.implicitHeight : 0, dueLine.visible ? dueLine.implicitHeight : 0)
                            Stamp {
                                id: backStamp
                                anchors.fill: parent
                                visible: !!row.loan && (row.loan.end !== "open" || row.loan.overdue)
                                red: !!row.loan && (row.loan.end === "written_off" || row.loan.overdue)
                                text: !row.loan ? ""
                                      : row.loan.end === "returned" ? row.ended
                                      : row.loan.end === "written_off" ? qsTr("NOT RETURNED")
                                      : qsTr("OVERDUE") + "\n" + qsTr("due %1").arg(row.due)
                                said: !row.loan ? ""
                                      : row.loan.end === "returned" ? qsTr("Returned on %1").arg(row.ended)
                                      : row.loan.end === "written_off" ? qsTr("Not returned")
                                      : qsTr("Overdue, due back on %1").arg(row.due)
                                tilt: -row.tilts[(row.index + 2) % row.tilts.length]
                            }
                            // Still out, and due back on a day yet to come: pencilled in, not stamped.
                            Label {
                                id: dueLine
                                objectName: "cardDue"
                                anchors.centerIn: parent
                                width: Math.min(implicitWidth, parent.width)
                                visible: !!row.loan && row.loan.end === "open" && !row.loan.overdue && !!row.loan.due
                                text: qsTr("due %1").arg(row.due)
                                horizontalAlignment: Text.AlignHCenter
                                wrapMode: Text.Wrap
                                font.family: "monospace"
                                font.pixelSize: 11
                                font.italic: true
                                color: card.faint
                                Accessible.ignored: true
                            }
                        }
                    }
                    // The row's rule, and the columns' between the stamps.
                    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: card.rule }
                    Rectangle { x: parent.width - sheet.backWidth - sheet.lentWidth; height: parent.height; width: 1; color: card.rule }
                    Rectangle { x: parent.width - sheet.backWidth; height: parent.height; width: 1; color: card.rule }
                }
            }
        }
    }
    Flow {
        Layout.fillWidth: true
        Layout.bottomMargin: 6
        visible: card.lendable || card.open.length > 0
        spacing: 6
        AppButton {
            id: cardLend
            objectName: "cardLend"
            visible: card.lendable
            text: qsTr("Lend")
            Accessible.name: qsTr("Lend %1").arg(card.name)
            focusPolicy: Qt.NoFocus
            onClicked: loanActions.lend(card.bookId, card.card.copy)
        }
        Repeater {
            model: card.open
            AppButton {
                required property var modelData
                objectName: "cardReturned"
                // Which of two, by who has it.
                text: card.open.length > 1 ? qsTr("Back from %1").arg(modelData.borrower) : qsTr("Returned")
                Accessible.name: card.open.length > 1 ? qsTr("%1 came back from %2").arg(card.name).arg(modelData.borrower)
                                                      : qsTr("%1 came back").arg(card.name)
                focusPolicy: Qt.NoFocus
                onClicked: loanActions.takeBack(card.bookId, modelData.id)
            }
        }
        // Or not back at all (#407): asked first, the loan is written off
        // and the copy leaves; this card stays with the book.
        Repeater {
            model: card.open
            AppButton {
                required property var modelData
                objectName: "cardWriteOff"
                text: card.open.length > 1 ? qsTr("Not back from %1").arg(modelData.borrower) : qsTr("Not coming back")
                Accessible.name: card.open.length > 1 ? qsTr("%1 is not coming back from %2").arg(card.name).arg(modelData.borrower)
                                                      : qsTr("%1 is not coming back").arg(card.name)
                focusPolicy: Qt.NoFocus
                onClicked: loanActions.writeOff(card.bookId, modelData.id)
            }
        }
    }
}
