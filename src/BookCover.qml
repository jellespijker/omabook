import QtQuick
import QtQuick.Controls

// A book on the shelf: its cover, or its title on a plain tile when it has
// none, with how far it has been read along the bottom edge. A book that is
// not a file says so in a corner, and one that is finished or waiting to be
// read carries a small mark. A plugin's launcher (something to start, such
// as a new story) is no book: without a picture of its own its cover is
// drawn from the theme, open rather than bound, with a mark to begin. A
// book the search found by what is known of it says what along its foot.
Item {
    id: tile
    property url cover
    property string title
    property string authors
    property real percent: 0
    property bool current: false
    // "to-read", "reading", "read" or nothing; "paper", "both", "none" (a
    // wish), "digital" or nothing.
    property string status
    property string held
    // The book's number, for the corner to say how much of it is lent out (#376), or how many paper copies there
    // are of it when there are several (#395); 0 where that isn't shown.
    property var bookId: 0
    readonly property int copies: {
        backend.revision
        return bookId > 0 && (held === "paper" || held === "both") ? backend.copies.count(bookId) : 0
    }
    readonly property bool wish: held === "none"
    readonly property bool launcher: held === "launcher"
    // What found it (BookListModel::knownFor), when the search found it by what is known.
    property var found: ({})
    // Its LendingDesk summary, of a paper book: the pill says it in place of "Paper".
    readonly property var loan: {
        backend.lending.revision
        return bookId > 0 && (held === "paper" || held === "both") ? backend.lending.summary(bookId) : ({})
    }
    LoanWords { id: loanWords }

    Rectangle {
        id: frame
        anchors.fill: parent
        radius: Math.min(4, theme.radius)
        color: tile.launcher ? Qt.tint(theme.background, Qt.alpha(theme.accent, 0.10)) : theme.colors.selection
        border.color: tile.launcher && picture.status !== Image.Ready ? theme.accent : "transparent"
        border.width: tile.launcher ? 1 : 0
        clip: true

        Glyph {
            objectName: "launcherMark"
            visible: tile.launcher && picture.status !== Image.Ready
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: parent.top
            anchors.topMargin: Math.round(tile.height * 0.14)
            name: "plus"
            size: Math.round(Math.max(18, Math.min(56, tile.width / 3.2)))
            color: theme.accent
        }
        // The title takes what the author line, and the band of what found
        // it, leave above them: down to a quarter of the width from the foot
        // without the band, as far above it with one.
        Label {
            visible: picture.status !== Image.Ready
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: byline.top
            anchors.margins: Math.round(tile.width / 12)
            anchors.topMargin: tile.launcher ? Math.round(tile.height * 0.14 + Math.max(18, Math.min(56, tile.width / 3.2)) + 8) : Math.round(tile.width / 12)
            anchors.bottomMargin: Math.max(Math.round(tile.width / 24), Math.round(tile.width / 6 - byline.height))
            text: tile.title
            font.pixelSize: Math.round(Math.max(12, Math.min(24, tile.width / 10)))
            font.bold: true
            wrapMode: Text.Wrap
            elide: Text.ElideRight
            maximumLineCount: 6
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
        Label {
            id: byline
            visible: picture.status !== Image.Ready
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: Math.round(tile.width / 12)
            anchors.bottomMargin: Math.round(tile.width / 12) + (foundBand.visible ? foundBand.height : 0)
            text: tile.authors
            // Muted would be too faint on the tile, which is the selection color.
            opacity: 0.7
            font.pixelSize: Math.round(Math.max(11, Math.min(16, tile.width / 13)))
            elide: Text.ElideRight
            horizontalAlignment: Text.AlignHCenter
        }

        Image {
            id: picture
            anchors.fill: parent
            source: tile.cover
            // Decoded at the pixels it is shown in, off the GUI thread: a
            // shelf of hundreds of covers scrolls without a hitch. In steps,
            // so a window being resized decodes a cover again only now and then.
            sourceSize.width: Math.min(720, 180 * Math.max(1, Math.ceil(tile.width * Screen.devicePixelRatio / 180)))
            asynchronous: true
            fillMode: Image.PreserveAspectCrop
        }

        // Over the cover's foot, on a band of the background so it reads
        // over any picture.
        Rectangle {
            id: foundBand
            objectName: "foundBand"
            visible: why.shown
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: why.implicitHeight + 8
            color: Qt.alpha(theme.background, 0.88)
            FoundBy {
                id: why
                anchors.fill: parent
                anchors.leftMargin: 6
                anchors.rightMargin: 6
                known: tile.found
                fontSize: Math.round(Math.max(11, Math.min(14, tile.width / 14)))
            }
        }

        Rectangle {
            visible: tile.percent > 0 && tile.status !== "read"
            anchors.left: parent.left
            anchors.bottom: parent.bottom
            height: 3
            width: parent.width * Math.min(1, tile.percent / 100)
            color: theme.accent
        }
    }

    // A wish is not on the shelf yet: it is drawn fainter, inside a line.
    Rectangle {
        visible: tile.wish
        anchors.fill: frame
        radius: frame.radius
        color: Qt.alpha(theme.background, 0.45)
        border.color: theme.colors.muted
        border.width: 1
    }

    // Paper, a wish, or how much of it is lent out; overdue in the warning colour, and in words.
    Rectangle {
        objectName: "heldBadge"
        readonly property bool warns: loanWords.warns(tile.loan)
        visible: badge.text !== "" && tile.width >= 72
        anchors.left: frame.left
        anchors.top: frame.top
        anchors.margins: 6
        width: Math.min(badge.implicitWidth + 12, frame.width - 12)
        height: badge.implicitHeight + 4
        radius: Math.min(4, theme.radius)
        color: warns ? theme.colors.orange : theme.background
        border.color: warns ? theme.colors.orange : theme.colors.selection
        Accessible.name: badge.text
        Label {
            id: badge
            objectName: "heldBadgeText"
            anchors.centerIn: parent
            width: Math.min(implicitWidth, parent.width - 12)
            // What is lent out while a copy is out (#376), else "Paper", and "Paper × 2" of a book one has two copies of.
            text: {
                translator.language
                const lent = loanWords.pill(tile.loan)
                return tile.wish ? qsTr("Wishlist") : lent !== "" ? lent
                     : tile.copies > 1 ? qsTr("Paper × %1").arg(tile.copies.toLocaleString(Qt.locale(), 'f', 0))
                     : tile.held === "paper" || tile.held === "both" ? qsTr("Paper") : ""
            }
            color: parent.warns ? backend.books.inkOn(theme.colors.orange) : theme.foreground
            elide: Text.ElideRight
            font.pixelSize: 11
        }
    }

    // Finished is a check; meaning to read it is a ribbon.
    Rectangle {
        objectName: "statusMark"
        visible: (tile.status === "read" || tile.status === "to-read") && tile.width >= 72
        anchors.right: frame.right
        anchors.top: frame.top
        anchors.margins: 6
        width: 20
        height: 20
        radius: 10
        color: tile.status === "read" ? theme.accent : theme.background
        border.color: tile.status === "read" ? theme.accent : theme.colors.selection
        Glyph {
            anchors.centerIn: parent
            name: tile.status === "read" ? "check" : "ribbon"
            size: tile.status === "read" ? 14 : 12
            color: tile.status === "read" ? theme.accentForeground : theme.foreground
        }
    }

    Rectangle {
        visible: tile.current
        anchors.fill: frame
        anchors.margins: -4
        radius: frame.radius + 4
        color: "transparent"
        border.color: theme.accent
        border.width: 2
    }
}
