// Cable TDR (TDR_v2): the sweeps of a CableTdrSession on the connected analyzer. See cabletdrcontroller.h.

#include "cabletdrcontroller.h"

#include "analyzer/analyzerpro.h"
#include "analyzer/analyzerparameters.h"
#include "analyzer/customanalyzer.h"
#include "settings.h"

#include <QSettings>
#include <algorithm>

extern int g_maxDots; // main.cpp

namespace {
// no point for this long: the analyzer stopped answering (unplugged, out of BLE range)
const int WATCHDOG_MS = 15000;
}

CableTdrController::CableTdrController(AnalyzerPro *analyzer, QObject *parent)
    : QObject(parent)
    , m_analyzer(analyzer)
{
    m_watchdog.setSingleShot(true);
    m_watchdog.setInterval(WATCHDOG_MS);
    connect(&m_watchdog, &QTimer::timeout, this, &CableTdrController::onTimeout);
    connect(m_analyzer, &AnalyzerPro::newData, this, &CableTdrController::onNewData);
    connect(m_analyzer, &AnalyzerPro::measurementComplete, this, &CableTdrController::onMeasurementComplete);
    connect(m_analyzer, &AnalyzerPro::deviceDisconnected, this, &CableTdrController::onDisconnected);
}

CableTdrController::Blocked CableTdrController::canStart() const
{
    switch (m_analyzer->connectionType()) {
    case ReDeviceInfo::WRONG:
        return Blocked::NoAnalyzer;
    case ReDeviceInfo::NANO:
        return Blocked::NotSupported;     // other limits and port plane, not in the corpus
    default:
        break;
    }
    if (m_analyzer->isMeasuring() || busy())
        return Blocked::AnalyzerBusy;
    return Blocked::None;
}

tdr::CableTdrSession::Device CableTdrController::device() const
{
    tdr::CableTdrSession::Device dev;
    // AnalyzerParameters and CustomAnalyzer keep kHz (as the continuous sweep in MainWindow)
    qint64 minKHz = 100, maxKHz = 0;
    if (AnalyzerParameters *p = AnalyzerParameters::current()) {
        minKHz = p->minFq().toLongLong();
        maxKHz = p->maxFq().toLongLong();
    }
    if (CustomAnalyzer::customized()) {
        if (CustomAnalyzer *ca = CustomAnalyzer::getCurrent()) {
            minKHz = ca->minFq().toLongLong();
            maxKHz = ca->maxFq().toLongLong();
        }
    }
    dev.minHz = std::max<qint64>(minKHz, 1) * 1000;
    dev.maxHz = std::max<qint64>(maxKHz * 1000, dev.minHz);
    // AntScope2 counts intervals (FRX N gives N + 1 points); BLE analyzers report their maximum
    // (std::min): a Windows header included before this one defines min() as a macro
    dev.maxPoints = (std::min)(g_maxDots + 1, tdr::CableTdrSession::MAX_POINTS);
    return dev;
}

bool CableTdrController::start(const tdr::CableTdrSession::Input &in)
{
    if (canStart() != Blocked::None)
        return false;
    run(m_session.start(in, device()));
    return true;
}

void CableTdrController::stop()
{
    if (!busy())
        return;
    const bool waiting = m_waiting;
    m_waiting = false;
    m_watchdog.stop();
    if (waiting)
        m_analyzer->on_stopMeasure();
    m_session.abort();
    end();
}

void CableTdrController::run(const tdr::CableTdrSession::Request &q)
{
    m_request = q;
    m_sweep = tdr::CableTdrSession::Sweep();
    m_expected = q.intervals + 1;
    m_waiting = true;
    m_clock.start();
    m_watchdog.start();
    emit sweepStarted(m_expected, q.lowPoint);
    m_analyzer->on_measureTdr(q.startHz, q.stopHz, q.intervals);
}

void CableTdrController::onNewData(RawData data)
{
    if (!m_waiting)
        return;
    m_sweep.f.push_back(data.fq * 1e6);   // RawData: MHz
    m_sweep.r.push_back(data.r);
    m_sweep.x.push_back(data.x);
    m_watchdog.start();
    emit progress(int(m_sweep.f.size()), m_expected);
}

void CableTdrController::onMeasurementComplete()
{
    if (!m_waiting)
        return;
    m_waiting = false;
    m_watchdog.stop();
    // after the other receivers of measurementComplete (MainWindow resets the analyzer state):
    // only then may the next sweep start
    QTimer::singleShot(0, this, &CableTdrController::takeSweep);
}

void CableTdrController::takeSweep()
{
    if (!busy())
        return;                           // stopped meanwhile
    const bool lowPoint = m_request.lowPoint;
    if (!lowPoint)
        learnMsPerPoint(int(m_sweep.f.size()));
    const std::optional<tdr::CableTdrSession::Request> next = m_session.onSweep(m_sweep);
    // a result after the TDR sweep (shown at once) and after the 100 kHz point (refined);
    // not after the coarse pass or before D5: the next pass replaces it
    if (m_session.hasResult() && (lowPoint || !next || next->lowPoint))
        emit resultReady();
    if (next)
        run(*next);
    else
        end();
}

void CableTdrController::onDisconnected()
{
    if (!busy())
        return;
    m_waiting = false;
    m_watchdog.stop();
    m_session.abort();
    end();
}

void CableTdrController::onTimeout()
{
    stop();
}

void CableTdrController::end()
{
    emit finished();
}

QString CableTdrController::msKey() const
{
    QString name = m_analyzer->getModelString().trimmed();
    name.replace(' ', '_');
    return "tdr_ms_per_point_" + name;
}

double CableTdrController::msPerPoint() const
{
    QSettings s(Settings::setIniFile(), QSettings::IniFormat);
    s.beginGroup("CableTdr");
    const double learned = s.value(msKey(), 0.0).toDouble();
    if (learned > 1)
        return learned;
    // as Android before the first sweep of a model
    const QString name = m_analyzer->getModelString().trimmed();
    if (name.startsWith("Stick 230", Qt::CaseInsensitive)) return 33;
    if (name.startsWith("Stick 500", Qt::CaseInsensitive)) return 60;
    if (name.startsWith("Stick", Qt::CaseInsensitive)) return 65;
    if (name.startsWith("Match", Qt::CaseInsensitive)) return 134;
    return 70;
}

void CableTdrController::learnMsPerPoint(int points)
{
    if (points < 50 || !m_clock.isValid())
        return;
    const double ms = double(m_clock.elapsed()) / points;
    if (ms < 5 || ms > 2000)
        return;
    QSettings s(Settings::setIniFile(), QSettings::IniFormat);
    s.beginGroup("CableTdr");
    const double old = s.value(msKey(), 0.0).toDouble();
    s.setValue(msKey(), old > 1 ? 0.5 * (old + ms) : ms);
}
