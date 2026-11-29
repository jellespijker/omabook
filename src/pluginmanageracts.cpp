// What is done to one plugin from the plugin manager (PluginManager): tried
// again, its error forgotten, approved (#316) and moved in the order.

#include "pluginapproval.h"
#include "pluginmanager.h"
#include "plugins.h"
#include "plugintools.h"
#include "scriptplugins.h"

void PluginManager::retry(const QString &id) {
    const QString name = id.section(':', 1);
    PluginTools::dismissError(m_registry->folder(), name);
    m_scripts->retry(name);
    refresh();
    emit touched();
}

void PluginManager::dismissError(const QString &id) {
    PluginTools::dismissError(m_registry->folder(), id.section(':', 1));
    refresh();
    emit touched();
}

void PluginManager::approve(const QString &id, const QStringList &shown) {
    refresh(); // it may have been written a moment ago
    if (pluginFolder(id).isEmpty())
        return;
    // Only what was shown: one whose plugin.json asked for more since stays off.
    PluginApproval::approve(*m_settings, m_registry->folder(), id.section(':', 1), shown);
    m_registry->setEnabled(id, true);
    m_scripts->reload();
    refresh();
    emit touched();
}

bool PluginManager::move(const QString &id, int by) {
    if (!m_registry->move(id, by))
        return false;
    refresh();
    emit touched();
    return true;
}
