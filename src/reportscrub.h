#pragma once

#include <QString>
#include <QStringList>

// What every word of a report passes through before it leaves the computer
// (#17, ADR 0017). It is an allow-list: of a message only the words of its
// own technical English stay (reportwords.cpp), so a book's title, a name or a
// question, which no pattern could know, goes the same way as any other word
// it doesn't have. What can be told by its shape is said by what it is: a path
// by "~", "<library>" or "<path>" and its file's extension, an address, a
// token, an ISBN or a quoted value by a placeholder. Applying it twice changes
// nothing more.
namespace ReportScrub {

// What of this computer a message may name.
struct Place {
    QString home;
    QStringList libraries; // their folders
    QStringList people;    // the user's and the computer's names
    QStringList plugins;   // the names that may be said: the shipped registry's
};
// This computer's, with the libraries it keeps and the plugins that ship.
[[nodiscard]] Place here(const QStringList &libraries, const QStringList &plugins);

// A message as it may leave the computer.
[[nodiscard]] QString text(const QString &message, const Place &place = {});

// A source file of Omabook's own that a message came from, by its name alone
// ("library.cpp", a view in the program's resources); empty for any other file.
[[nodiscard]] QString sourceFile(const QString &file);

// A name out of the program's code, a function's or a type's; empty for what
// doesn't read as one.
[[nodiscard]] QString codeName(const QString &name);

// One of the shipped plugins named here, "other" for any other plugin, empty
// for none.
[[nodiscard]] QString plugin(const QString &name, const Place &place);

} // namespace ReportScrub
