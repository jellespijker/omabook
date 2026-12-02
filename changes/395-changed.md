---
section: Changed
---
- "No paper copy" said of a book (`omabook set --paper no`, the tools' `paper: false`) no longer removes copies that carry details of their own, nor a copy that is lent out: it is refused and says why, and each copy is removed by itself. In the window the "On my shelf" tick is only for a book with no copy, which it gives its first; a book that has copies has them listed in its details instead (#395).
- `omabook isbn` of an ISBN the book already has a copy with adds nothing and says so; `--another` (`another: true` for `isbn_add`) adds a second copy of the same edition. A new book added by its ISBN keeps the year and publisher on its copy, not among its own details (#395).
