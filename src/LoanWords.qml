import QtQuick

// How much of a book is lent out, in words (#376): what the pill, the spine's
// label, the carousel's line and the list say of a book's loan summary
// (backend.lending.summary), in one place so that every view says it the same
// way. Which of the wordings applies is the summary's "state", worked out by
// the loans module; nothing here works it out again. A borrower is never named.
QtObject {
    // A day kept as 2026-03-10, as the desktop's language writes it; noon, so
    // that no time zone moves it to another day.
    function day(iso) {
        return iso ? new Date(iso + "T12:00:00").toLocaleDateString(Qt.locale(), Locale.ShortFormat) : ""
    }
    // "Lent out · 3/1/26", "1 of 2 lent out", "Overdue · due 3/5/26", or
    // nothing for a book that is at home.
    function pill(summary) {
        if (!summary || !summary.state)
            return ""
        if (summary.state === "overdue")
            return qsTr("Overdue · due %1").arg(day(summary.overdue))
        if (summary.state === "all_out")
            return qsTr("Lent out · %1").arg(day(summary.since))
        if (summary.state === "some_out")
            return qsTr("%1 of %2 lent out").arg(Number(summary.out).toLocaleString(Qt.locale(), 'f', 0))
                                             .arg(Number(summary.copies).toLocaleString(Qt.locale(), 'f', 0))
        return ""
    }
    // Whether it is said in the warning colour: a loan is overdue.
    function warns(summary) {
        return !!summary && summary.state === "overdue"
    }
}
