import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// How a book, or an author, writes (#176): a few plain lines and two small
// charts, never past where the books were read. Shown in a book's details and
// on an author's page in the graph.
ColumnLayout {
    id: section
    // A book's number, or else an author's name with the graph's tenant.
    property var bookId: 0
    property string author: ""
    property string tenant: ""
    readonly property var profile: {
        backend.styles.revision
        backend.revision
        if (author !== "") return backend.styles.author(author, tenant)
        return bookId > 0 ? backend.styles.book(bookId) : ({})
    }
    readonly property string status: profile.state || "none"
    readonly property var measures: profile.measures || null
    readonly property var described: profile.described || null
    readonly property bool describing: bookId > 0 && backend.styles.describing === bookId
    // Whether there is something to describe, or to describe again.
    readonly property bool offered: profile.describable === true || profile.redescribable === true
    visible: status !== "none"
    spacing: 4

    StyleWords { id: words }

    // A line of the profile.
    component Line: Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
    }
    component Caption: Line {
        Layout.topMargin: 4
        color: theme.colors.muted
        font.pixelSize: 12
    }

    Caption { objectName: "styleTitle"; text: qsTr("How it is written") }
    Line {
        objectName: "styleState"
        visible: text !== ""
        color: theme.colors.muted
        text: section.status === "unread" ? qsTr("Read on to see how it is written.")
              : section.status === "measuring" ? qsTr("Measuring how it is written…")
              : section.author !== "" ? qsTr("From %Ln books, as far as you have read them.", "", (section.profile.books || []).length)
              : section.profile.whole === false ? qsTr("As far as you have read.") : ""
    }
    Repeater {
        model: words.measured(section.measures)
        Line {
            required property string modelData
            objectName: "styleMeasure"
            text: modelData
        }
    }
    Caption {
        visible: bars.visible
        text: qsTr("Sentence length, in words")
    }
    StyleBars {
        id: bars
        objectName: "styleBars"
        Layout.fillWidth: true
        visible: !!(section.measures && section.measures.sentence_length)
        histogram: visible ? section.measures.sentence_length.histogram : []
    }
    Repeater {
        model: words.described(section.described)
        Line {
            required property string modelData
            objectName: "styleSaid"
            text: modelData
        }
    }
    Caption {
        visible: curve.visible
        text: qsTr("Tension, part by part")
    }
    StyleCurve {
        id: curve
        objectName: "styleCurve"
        Layout.fillWidth: true
        // An author's books each have a curve of their own, on their own page.
        visible: !!(section.described && section.described.chapters)
        chapters: visible ? section.described.chapters : []
        sections: section.profile.sections || 0
    }
    AppButton {
        objectName: "styleDescribe"
        runs: "library.style_describe"
        Layout.topMargin: 4
        visible: section.describing || section.offered
        enabled: section.describing || backend.styles.describing === 0
        text: section.describing ? qsTr("Stop Describing")
              : section.profile.redescribable === true ? qsTr("Describe Again") : qsTr("Describe with AI")
        focusPolicy: Qt.NoFocus
        onClicked: {
            if (section.describing) backend.styles.stop()
            else backend.styles.describe(section.bookId, section.profile.redescribable === true)
        }
    }
    Caption {
        visible: section.describing || section.offered
        text: section.describing ? qsTr("The AI is describing the chapters you have read…")
                                 : qsTr("Sends the chapters you have read to the model for quick work.")
    }
    Line {
        objectName: "styleProblem"
        visible: section.bookId > 0 && backend.styles.problem !== "" && !section.describing
        color: theme.colors.muted
        text: backend.styles.problem
    }
}
