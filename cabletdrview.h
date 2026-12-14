#ifndef CABLETDRVIEW_H
#define CABLETDRVIEW_H

// Cable TDR (TDR_v2): the page of the tab - step and impulse response against distance and |Z|
// on the right axis, with a cursor, as the Cable TDR screen of Android / iOS.
//
// Cursor: click or drag on the chart, Left / Right keys (Shift: 10 samples). It starts at the
// cable end; without one at the earlier reflection; else at 0 m when the end is inside the skip
// zone, else in the middle of the cable (at 0 m it showed the connector).
// Zoom: mouse wheel on the distance axis around the mouse, double click: the whole range.
// Without a result the chart is empty with its axes over the planned range; while a new
// measurement runs the previous result is drawn in grey.

#include "tdr/cabletdrsession.h"

#include <QList>
#include <QWidget>

class QCPAbstractItem;
class QCPItemStraightLine;
class QCustomPlot;
class QLabel;
class QMouseEvent;
class QWheelEvent;

/** A sweep kept for comparison: drawn as a dashed step response, recalculated with the current VF. */
struct CableTdrRef {
    QString name;
    tdr::CableTdrSession::Sweep sweep;
    std::optional<tdr::TdrCalculator::LowPoint> low;
};

class CableTdrView : public QWidget
{
    Q_OBJECT

public:
    explicit CableTdrView(QWidget *parent = nullptr);

    /**
     * @param lengthHintM length entered (for the cursor when no end was found); <= 0: unknown
     */
    void showAnalysis(const tdr::CableTdrSession::Analysis &a, bool metric, double lengthHintM = -1);
    void clear();
    /** Range of the planned sweep, m (<= 0: unknown) - the axis of the empty chart. */
    void setPlannedRange(double rangeM, bool metric);
    /** A new measurement started (true): the result shown is drawn in grey until the next one. */
    void setStale(bool stale);
    QCustomPlot *plot() const { return m_plot; }

    /** Cursor distance, m (-1: no result). */
    double cursorM() const;
    void setCursorM(double m);

    /** Comparison, as Android: up to MAX_REFS sweeps; returns true if the oldest one was dropped. */
    bool keepForComparison(const CableTdrRef &ref);
    void clearComparison();
    const QList<CableTdrRef> &comparison() const { return m_refs; }
    static QColor refColor(int index);
    static constexpr int MAX_REFS = 3;

    /** As AntScope2 (and Android): smaller impulse values are drawn as 0. */
    static constexpr double IMPULSE_GATE = 0.015;
    /** |Z| axis up to 6 * Z0 (300 Ohm for a 50 Ohm cable). */
    static constexpr double Z_AXIS_FACTOR = 6;

protected:
    void keyPressEvent(QKeyEvent *e) override;
    void changeEvent(QEvent *e) override;

private slots:
    void onMouse(QMouseEvent *e);
    void onWheel(QWheelEvent *e);
    void onDoubleClick(QMouseEvent *e);

private:
    void setCursorIndex(int i);
    QString unit() const;
    void drawEmpty();
    void retranslate();
    void drawComparison();
    void applyColors();
    double fullRangeShown() const;   // x axis maximum, shown units

    QCustomPlot *m_plot;
    QLabel *m_readout;
    QCPItemStraightLine *m_cursor = nullptr;

    tdr::CableTdrSession::Analysis m_a;   // what is shown (copy: the session may move on)
    bool m_metric = true;
    int m_cursorIndex = -1;
    bool m_stale = false;
    double m_plannedRangeM = -1;
    QList<QCPAbstractItem *> m_markItems;  // end / earlier reflection lines and labels
    QList<CableTdrRef> m_refs;
};

#endif // CABLETDRVIEW_H
