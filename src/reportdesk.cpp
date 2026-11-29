#include "reportdesk.h"

#include "reportstore.h"
#include "settings.h"

ReportDesk::ReportDesk(Settings *settings, Ground ground, QObject *parent)
    : QObject(parent), m_settings(settings), m_ground(std::move(ground)), m_on(why() == Reports::Why::On) {
    // The switch here, `omabook reports off` in a terminal, an edit of config.json.
    connect(settings, &Settings::changed, this, &ReportDesk::follow);
}

Reports::Why ReportDesk::why() const { return Reports::decide(m_ground.build, m_ground.configFile, m_ground.environment); }

bool ReportDesk::available() const { return Reports::parseDsn(m_ground.build.dsn).has_value(); }

QString ReportDesk::heldOff() const {
    switch (why()) {
    case Reports::Why::NoReportsVariable:
        return tr("OMABOOK_NO_REPORTS is set, so none are sent.");
    case Reports::Why::DoNotTrack:
        return tr("DO_NOT_TRACK is set, so none are sent.");
    case Reports::Why::TestRun:
        return tr("This is a test run, so none are sent.");
    default:
        return {};
    }
}

bool ReportDesk::noticeOffered() const { return why() == Reports::Why::On && !m_settings->reportsTold(); }

void ReportDesk::answer(bool send) {
    // As `omabook reports` does: a no throws away what waited, and so does a yes after one.
    if (!send || !m_settings->reports())
        Reports::Store(m_ground.folder).forget();
    m_settings->setReports(send);
    m_settings->setReportsTold(true);
    // Sent from now on, where this run may send at all.
    if (send && why() == Reports::Why::On)
        m_ground.apply(true);
}

void ReportDesk::ending() {
    if (m_shown && !m_settings->reportsTold())
        m_settings->setReportsTold(true);
}

QString ReportDesk::lastReport() const { return QString::fromUtf8(Reports::Store(m_ground.folder).last()); }

void ReportDesk::resetId() const { Reports::Store(m_ground.folder).resetId(); }

void ReportDesk::follow() {
    if (const bool on = why() == Reports::Why::On; on != m_on) {
        m_on = on;
        m_ground.apply(on);
    }
    emit changed();
}
