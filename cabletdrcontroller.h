#ifndef CABLETDRCONTROLLER_H
#define CABLETDRCONTROLLER_H

// Cable TDR (TDR_v2): runs the sweeps of a tdr::CableTdrSession on the connected analyzer.
// The sweeps go through AnalyzerPro::on_measureTdr(), not on_measure(): no row in the table of
// measurements, the SWR range and points of the user unchanged, nothing on the other charts.

#include "tdr/cabletdrsession.h"

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>

class AnalyzerPro;
#include "analyzer/analyzerparameters.h"

class CableTdrController : public QObject
{
    Q_OBJECT

public:
    explicit CableTdrController(AnalyzerPro *analyzer, QObject *parent = nullptr);

    /** Why start() cannot run now. */
    enum class Blocked { None, NoAnalyzer, NotSupported, AnalyzerBusy };
    Blocked canStart() const;

    /** Limits of the connected analyzer (custom analyzer included). */
    tdr::CableTdrSession::Device device() const;

    bool start(const tdr::CableTdrSession::Input &in);
    void stop();
    bool busy() const { return m_session.busy(); }

    const tdr::CableTdrSession &session() const { return m_session; }
    tdr::CableTdrSession &session() { return m_session; }

    /** Learned time per point of this analyzer model, ms (for the plan text); a default before. */
    double msPerPoint() const;

signals:
    /** A sweep started: points expected; lowPoint for the 100 kHz point. */
    void sweepStarted(int points, bool lowPoint);
    void progress(int received, int expected);
    /** A result is there (after the TDR sweep and again after the 100 kHz point). */
    void resultReady();
    /** The sequence is over: state() Done, Failed or Idle (stopped). */
    void finished();

private slots:
    void onNewData(RawData data);
    void onMeasurementComplete();
    void onDisconnected();
    void onTimeout();

private:
    void run(const tdr::CableTdrSession::Request &q);
    void takeSweep();
    void end();
    QString msKey() const;
    void learnMsPerPoint(int points);

    AnalyzerPro *m_analyzer;
    tdr::CableTdrSession m_session;
    tdr::CableTdrSession::Request m_request;
    tdr::CableTdrSession::Sweep m_sweep;
    bool m_waiting = false;           // a sweep of ours is running
    int m_expected = 0;
    QTimer m_watchdog;                // no point for a while: the analyzer is gone or stopped
    QElapsedTimer m_clock;
};

#endif // CABLETDRCONTROLLER_H
