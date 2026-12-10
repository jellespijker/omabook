<!-- Troubleshooting: https://jellespijker.github.io/omabook/help/troubleshooting.html -->

# Troubleshooting

**The AI page says a model is missing**

Press Test on the row. Omabook looks at what the server has and offers one that can do the job, or a small known one to download with one press.

**A Kindle or Word file opens slowly the first time**

Omabook converts it to EPUB once, with Calibre’s ebook-convert. The original stays beside the result.

**Nothing happens when I dictate**

Dictation listens only after you press it, and not at all with AI off. Check the Speech to text row’s Test.

**The graph is empty**

It grows as you finish chapters. Set it to “only when you ask” and run omabook graph build, or check that AI is on.

**The hub says its work has stopped**

Work that keeps failing for the same reason, such as an AI server the hub can’t reach, stops after three books and says why in the Hubs panel and in omabook hub status. Fix what it names, then press Try Again or run omabook hub retry.

**A backup warns in red**

Open the Snapshots panel with Shift+B. It says what is wrong first (a snapshot over two days old, a failed check, a disk that isn’t plugged in) and what to do about it.

**A scan left books waiting**

Press Z for the review list. Each waiting book is shown beside its piece of the photo: type its ISBN or title and press Add, or Dismiss it. They wait for as long as you like.

Still stuck? [Open an issue](https://github.com/jellespijker/omabook/issues). Failures are shown with a code and worded where you see them.
