#include "logrows.h"

#include <QSet>
#include <QSqlQuery>
#include <QVariant>
#include <tuple>

#include "changelog.h"
#include "statements.h"

using namespace Qt::StringLiterals;

namespace {

// The names read so far: asked for one again, the one held already.
class Names {
public:
    [[nodiscard]] QString shared(const QVariant &value) { return *m_held.insert(value.toString()); }

private:
    QSet<QString> m_held;
};

} // namespace

void LogRows::each(const Library &library, const QString &sql, const QVariantList &values,
                   const std::function<void(const SpaceOperation &)> &row) {
    Names names;
    ChangeLog::statements(library).each(sql, values, [&row, &names](const QSqlQuery &query) {
        row({.space = names.shared(query.value(0)),
             .device = names.shared(query.value(1)),
             .seq = query.value(2).toLongLong(),
             .hlc = query.value(3).toLongLong(),
             .author = names.shared(query.value(4)),
             .entity = names.shared(query.value(5)),
             .id = names.shared(query.value(6)),
             .field = names.shared(query.value(7)),
             .value = query.value(8).toString(),
             .signer = names.shared(query.value(9)),
             .signature = query.value(10).toByteArray()});
    });
}

// A savepoint of no writes: the database's read of one moment, held until released.
LogRows::Unchanging::Unchanging(const Library &library) : m_library(library) {
    // Refused, each read is of the log as it is then.
    std::ignore = ChangeLog::statements(m_library).run(u"SAVEPOINT reading_the_log"_s);
}

LogRows::Unchanging::~Unchanging() { std::ignore = ChangeLog::statements(m_library).run(u"RELEASE reading_the_log"_s); }

QList<SpaceOperation> LogRows::read(const Library &library, const QString &sql, const QVariantList &values) {
    QList<SpaceOperation> list;
    each(library, sql, values, [&list](const SpaceOperation &op) { list.append(op); });
    return list;
}
