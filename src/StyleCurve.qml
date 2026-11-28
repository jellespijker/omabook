import QtQuick

// The tension of each chapter described, along the length of the whole book:
// the line stops where the reader is. A turn of the story is a larger dot.
// Read from the right in a right-to-left language.
Canvas {
    id: curve
    // [{section, tension, turn}], in order.
    property var chapters: []
    // The book's sections.
    property int sections: 0
    readonly property bool mirrored: win.rightToLeft
    readonly property color line: theme.accent
    readonly property color ground: theme.colors.selection
    implicitHeight: 56
    Accessible.role: Accessible.Chart
    Accessible.name: qsTr("Tension, from 0 to 10, of each part described: %1").arg(
        chapters.map(chapter => qsTr("part %1: %2").arg(chapter.section + 1).arg(chapter.tension)).join("; "))

    // Where a chapter stands.
    function at(chapter) {
        const room = 5
        const along = (chapter.section + 1) / Math.max(1, sections, chapter.section + 1)
        const x = room + along * (width - 2 * room)
        return Qt.point(mirrored ? width - x : x, height - room - chapter.tension / 10 * (height - 2 * room))
    }

    onChaptersChanged: requestPaint()
    onSectionsChanged: requestPaint()
    onMirroredChanged: requestPaint()
    onLineChanged: requestPaint()
    onGroundChanged: requestPaint()
    onWidthChanged: requestPaint()
    onPaint: {
        const context = getContext("2d")
        context.reset()
        context.fillStyle = ground
        context.fillRect(0, height - 1, width, 1)
        context.strokeStyle = line
        context.fillStyle = line
        context.lineWidth = 2
        context.beginPath()
        for (let i = 0; i < chapters.length; ++i) {
            const point = at(chapters[i])
            if (i === 0) context.moveTo(point.x, point.y)
            else context.lineTo(point.x, point.y)
        }
        context.stroke()
        for (const chapter of chapters) {
            const point = at(chapter)
            context.beginPath()
            context.arc(point.x, point.y, chapter.turn ? 4 : 2, 0, 2 * Math.PI)
            context.fill()
        }
    }
}
