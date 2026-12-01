#include "hubsecrets.h"

#include <QCryptographicHash>
#include <utility>

using namespace Qt::StringLiterals;

QString HubSecrets::fileOf(const QString &name) {
    // A secret's name holds a server's address: only its digest names the file.
    return u"ai-key-"_s + QString::fromLatin1(QCryptographicHash::hash(name.toUtf8(), QCryptographicHash::Sha256).toHex());
}

bool HubSecrets::lasting([[maybe_unused]] QString *why) const { return true; }

QString HubSecrets::get(const QString &name) const {
    if (const auto kept = m_place.secret(fileOf(name)))
        return QString::fromUtf8(*kept).trimmed();
    return m_otherwise.get(name);
}

// SecretStore's own signature, which every store overrides.
// ast-grep-ignore: prefer-expected-over-error-out-param
bool HubSecrets::put(const QString &name, const QString &secret, QString *error) {
    const auto kept = m_place.keepSecret(fileOf(name), secret.toUtf8());
    if (!kept && error != nullptr)
        *error = kept.error().text();
    return kept.has_value();
}

bool HubSecrets::forget(const QString &name) {
    m_place.forgetSecret(fileOf(name));
    return true;
}
