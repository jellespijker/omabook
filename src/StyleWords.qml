import QtQuick

// The words of a style profile (StyleDesk), in the window's language: how a
// book is told, and what the AI says of its chapters.
QtObject {
    readonly property var table: ({
        // Point of view and tense.
        "first": qsTr("First person"), "second": qsTr("Second person"),
        "third-close": qsTr("Third person, close"), "third-distant": qsTr("Third person, distant"),
        "past": qsTr("Past tense"), "present": qsTr("Present tense"), "mixed": qsTr("Past and present tense"),
        // How hard it is to read.
        "very-easy": qsTr("very easy"), "easy": qsTr("easy"), "medium": qsTr("middling"), "hard": qsTr("hard"),
        "very-hard": qsTr("very hard"),
        // Pace.
        "slow": qsTr("slow"), "steady": qsTr("steady"), "brisk": qsTr("brisk"), "breathless": qsTr("breathless"),
        // Where a story turns.
        "inciting": qsTr("the story starts moving"), "complication": qsTr("a complication"), "midpoint": qsTr("the midpoint"),
        "reversal": qsTr("a reversal"), "climax": qsTr("the climax"), "resolution": qsTr("the resolution"),
        // Tone.
        "warm": qsTr("warm"), "bleak": qsTr("bleak"), "playful": qsTr("playful"), "ominous": qsTr("ominous"),
        "melancholy": qsTr("melancholy"), "hopeful": qsTr("hopeful"), "tense": qsTr("tense"), "comic": qsTr("comic"),
        "solemn": qsTr("solemn"), "wistful": qsTr("wistful"), "matter-of-fact": qsTr("matter-of-fact"), "dreamlike": qsTr("dreamlike"),
        // Voice.
        "plain": qsTr("plain"), "lyrical": qsTr("lyrical"), "wry": qsTr("wry"), "formal": qsTr("formal"),
        "colloquial": qsTr("colloquial"), "ornate": qsTr("ornate"), "terse": qsTr("terse"), "analytical": qsTr("analytical"),
        // Tropes.
        "quest": qsTr("a quest"), "coming-of-age": qsTr("coming of age"), "found-family": qsTr("a found family"),
        "reluctant-hero": qsTr("a reluctant hero"), "mentor": qsTr("a mentor"), "rivals": qsTr("rivals"),
        "slow-romance": qsTr("a slow romance"), "enemies-to-allies": qsTr("enemies turned allies"), "revenge": qsTr("revenge"),
        "investigation": qsTr("an investigation"), "heist": qsTr("a heist"), "ticking-clock": qsTr("a race against time"),
        "secret-identity": qsTr("a secret identity"), "betrayal": qsTr("betrayal"), "redemption": qsTr("redemption"),
        "journey-home": qsTr("the journey home"), "stranger": qsTr("a stranger in a strange place"),
        "unreliable-narrator": qsTr("an unreliable narrator"), "frame-story": qsTr("a story within a story"),
        "flashbacks": qsTr("flashbacks"), "survival": qsTr("survival"), "intrigue": qsTr("intrigue")
    })
    function word(id) { translator.language; return table[id] || "" }
    function list(ids) { return (ids || []).map(word).filter(text => text !== "").join(", ") }
    function number(value, digits) { return Number(value || 0).toLocaleString(Qt.locale(), 'f', digits || 0) }
    function percent(share) { return number(Math.round((share || 0) * 100)) }

    // The measured layer in a few plain lines.
    function measured(measures) {
        translator.language
        if (!measures || !measures.sentence_length) return []
        const lines = []
        if (measures.point_of_view || measures.tense)
            lines.push([word(measures.point_of_view), word(measures.tense)].filter(text => text !== "").join(" · "))
        const sentence = measures.sentence_length
        lines.push(qsTr("Sentences of %1 words on average; nine in ten have %2 or fewer.")
                   .arg(number(sentence.mean, 1)).arg(number(sentence.p90)))
        if (measures.paragraph_length)
            lines.push(qsTr("Paragraphs of %1 words on average.").arg(number(measures.paragraph_length.mean)))
        lines.push(qsTr("%1% of the words are spoken by someone.").arg(percent(measures.dialogue_share)))
        if (measures.scene_share !== undefined)
            lines.push(qsTr("%1% told as scenes, the rest as summary.").arg(percent(measures.scene_share)))
        if (measures.vocabulary)
            lines.push(qsTr("Vocabulary: %1 different words in every 100.").arg(percent(measures.vocabulary.variety)))
        if (measures.reading_level)
            lines.push(qsTr("Reading level: %1 (LIX %2).").arg(word(measures.reading_level.band))
                       .arg(number(measures.reading_level.lix)))
        const chapters = measures.chapter_words || []
        if (chapters.length > 1) {
            const mean = chapters.reduce((sum, words) => sum + words, 0) / chapters.length
            lines.push(qsTr("%Ln chapters of %1 words on average.", "", chapters.length).arg(number(Math.round(mean))))
        }
        return lines
    }
    // What the AI said of the chapters.
    function described(said) {
        translator.language
        if (!said) return []
        const lines = []
        if ((said.tone || []).length) lines.push(qsTr("Tone: %1").arg(list(said.tone)))
        if ((said.voice || []).length) lines.push(qsTr("Voice: %1").arg(list(said.voice)))
        if (said.pace) lines.push(qsTr("Pace: %1").arg(word(said.pace)))
        if ((said.tropes || []).length) lines.push(qsTr("Story devices: %1").arg(list(said.tropes)))
        for (const turn of said.turns || [])
            lines.push(qsTr("Part %1: %2").arg(number(turn.section + 1)).arg(word(turn.turn)))
        return lines
    }
}
