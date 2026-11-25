// Cable TDR (TDR_v2): the chart of the tab, as drawChart() / showMarker() of the Android Cable TDR screen.

#include "cabletdrview.h"

#include "qcustomplot.h"

#include <QKeyEvent>
#include <QLabel>
#include <QLocale>
#include <QMouseEvent>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

namespace {
const double M_PER_FT = 0.3048;
// thicker than the default 1 px, thinner than the SWR curves (ACTIVE_GRAPH_PEN_WIDTH 5)
const double PEN_WIDTH = 2.5;
const double REF_PEN_WIDTH = 2.0;
const int MAX_CHART_POINTS = 2000;
const double DEFAULT_RANGE_M = 30;     // empty chart before any plan
const QColor COLOR_IMPULSE(0x60, 0x70, 0xF0);
const QColor COLOR_STEP(0x40, 0xC8, 0x40);
const QColor COLOR_Z(0xF0, 0x60, 0x60);
const QColor COLOR_END(Qt::red);
const QColor COLOR_FIRST(0xFF, 0x8C, 0x00);
const QColor COLOR_CURSOR(Qt::black);
const QColor COLOR_STALE(0xB4, 0xB4, 0xB4);
const QColor COLOR_MESSAGE(0x80, 0x80, 0x80);
const QColor REF_COLORS[CableTdrView::MAX_REFS] = {QColor(0x7B, 0x1F, 0xA2), QColor(0xF5, 0x7C, 0x00), QColor(0x00, 0x83, 0x8F)};
const int MAIN_GRAPHS = 3;             // impulse, step, |Z|; the comparison graphs follow
}

QColor CableTdrView::refColor(int index)
{
    return REF_COLORS[index % MAX_REFS];
}

CableTdrView::CableTdrView(QWidget *parent)
    : QWidget(parent)
{
    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(11, 11, 11, 11);
    m_plot = new QCustomPlot(this);
    m_plot->setObjectName(QStringLiteral("cabletdr_widget"));
    m_readout = new QLabel(this);
    m_readout->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(m_plot, 1);
    layout->addWidget(m_readout);
    setFocusPolicy(Qt::StrongFocus);       // Left / Right move the cursor
    m_plot->setFocusPolicy(Qt::NoFocus);
    connect(m_plot, &QCustomPlot::mousePress, this, &CableTdrView::onMouse);
    connect(m_plot, &QCustomPlot::mouseMove, this, &CableTdrView::onMouse);
    connect(m_plot, &QCustomPlot::mouseWheel, this, &CableTdrView::onWheel);
    connect(m_plot, &QCustomPlot::mouseDoubleClick, this, &CableTdrView::onDoubleClick);

    for (int i = 0; i < 2; i++)
        m_plot->addGraph(m_plot->xAxis, m_plot->yAxis);
    m_plot->addGraph(m_plot->xAxis, m_plot->yAxis2);
    // the QCustomPlot of AntScope2 keeps every axis at >= 0 unless told otherwise (QCPAxis::setRange)
    m_plot->yAxis->setRangeMin(-1.0);
    m_plot->yAxis->setRange(-1, 1);
    m_plot->yAxis2->setVisible(true);
    m_plot->mShowHint = false;             // its hint is about Ctrl + wheel for Y: not on this chart
    m_plot->legend->setVisible(true);
    m_plot->axisRect()->insetLayout()->setInsetAlignment(0, Qt::AlignTop | Qt::AlignLeft);   // empty there for an open and a short end
    applyColors();
    retranslate();
}

void CableTdrView::changeEvent(QEvent *e)
{
    QWidget::changeEvent(e);
    if (e->type() == QEvent::LanguageChange)
        retranslate();
}

void CableTdrView::retranslate()
{
    m_plot->setToolTip(tr("Click or drag: cursor · Left / Right: move it · mouse wheel: zoom · double click: whole range"));
    m_plot->graph(0)->setName(tr("Impulse response"));
    m_plot->graph(1)->setName(tr("Step response"));
    m_plot->graph(2)->setName(tr("|Z|, Ohm"));
    m_plot->yAxis->setLabel(tr("Reflection"));
    m_plot->yAxis2->setLabel(tr("|Z|, Ohm"));
    m_plot->xAxis->setLabel(m_metric ? tr("Distance, m") : tr("Distance, ft"));
    if (!m_a.res) {
        drawEmpty();
    } else if (m_stale) {
        m_readout->setText(tr("Measuring… (the previous result is drawn in grey)"));
        m_plot->replot();
    } else {
        setCursorIndex(m_cursorIndex);
    }
}

// ---------------------------------------------------------------- empty, stale

void CableTdrView::applyColors()
{
    const QColor c[3] = {m_stale ? COLOR_STALE : COLOR_IMPULSE, m_stale ? COLOR_STALE : COLOR_STEP,
                         m_stale ? COLOR_STALE : COLOR_Z};
    for (int i = 0; i < MAIN_GRAPHS; i++)
        m_plot->graph(i)->setPen(QPen(c[i], PEN_WIDTH));
    for (int i = MAIN_GRAPHS; i < m_plot->graphCount(); i++) {
        QPen pen = m_plot->graph(i)->pen();
        pen.setColor(m_stale ? COLOR_STALE : refColor(i - MAIN_GRAPHS));
        m_plot->graph(i)->setPen(pen);
    }
    for (QCPAbstractItem *item : m_markItems) {
        const QColor orig = item->property("tdrColor").value<QColor>();
        const QColor col = m_stale ? COLOR_STALE : orig;
        if (QCPItemStraightLine *l = qobject_cast<QCPItemStraightLine *>(item)) {
            QPen pen = l->pen();
            pen.setColor(col);
            l->setPen(pen);
        } else if (QCPItemText *t = qobject_cast<QCPItemText *>(item)) {
            t->setColor(col);
        }
    }
    if (m_cursor)
        m_cursor->setVisible(!m_stale);
    m_readout->setEnabled(!m_stale);     // dimmed by the style while the values are not current
}

void CableTdrView::setStale(bool stale)
{
    if (m_stale == stale)
        return;
    m_stale = stale;
    applyColors();
    if (m_a.res && stale)
        m_readout->setText(tr("Measuring… (the previous result is drawn in grey)"));
    else if (m_a.res)
        setCursorIndex(m_cursorIndex);
    m_plot->replot();
}

double CableTdrView::fullRangeShown() const
{
    const double k = m_metric ? 1.0 : 1.0 / M_PER_FT;
    if (m_a.res)
        return m_a.res->rangeM * k;
    return (m_plannedRangeM > 0 ? m_plannedRangeM : DEFAULT_RANGE_M) * k;
}

void CableTdrView::setPlannedRange(double rangeM, bool metric)
{
    m_plannedRangeM = rangeM;
    if (m_a.res)
        return;                          // a result is shown: its own range
    m_metric = metric;
    drawEmpty();
}

void CableTdrView::drawEmpty()
{
    // the axes over the planned range and a hint, instead of a dark empty page
    while (m_plot->graphCount() > MAIN_GRAPHS)
        m_plot->removeGraph(m_plot->graphCount() - 1);
    for (int i = 0; i < m_plot->graphCount(); i++)
        m_plot->graph(i)->clearData();
    m_plot->clearItems();
    m_cursor = nullptr;
    m_markItems.clear();
    QCPItemText *msg = new QCPItemText(m_plot);
    m_plot->addItem(msg);
    msg->position->setType(QCPItemPosition::ptAxisRectRatio);
    msg->position->setCoords(0.5, 0.5);
    msg->setPositionAlignment(Qt::AlignCenter);
    msg->setText(tr("Choose the cable on the right and press Measure (F9)."));
    msg->setColor(COLOR_MESSAGE);
    m_plot->legend->setVisible(false);
    m_plot->xAxis->setLabel(m_metric ? tr("Distance, m") : tr("Distance, ft"));
    m_plot->xAxis->setRange(0, fullRangeShown());
    m_plot->yAxis->setRange(-1, 1);
    m_plot->yAxis2->setRange(0, 2 * tdr::TdrCalculator::Z0_DEVICE);
    m_readout->clear();
    m_plot->replot();
}

void CableTdrView::clear()
{
    m_a = tdr::CableTdrSession::Analysis();
    m_cursorIndex = -1;
    m_stale = false;
    applyColors();
    drawEmpty();
}

// ---------------------------------------------------------------- result

void CableTdrView::showAnalysis(const tdr::CableTdrSession::Analysis &a, bool metric, double lengthHintM)
{
    if (!a.res) {
        clear();
        return;
    }
    m_a = a;
    m_metric = metric;
    m_stale = false;
    const tdr::TdrCalculator::Result &res = *a.res;
    const double k = metric ? 1.0 : 1.0 / M_PER_FT;
    const int stride = (std::max)(1, (res.length + MAX_CHART_POINTS - 1) / MAX_CHART_POINTS);
    const double zCap = Z_AXIS_FACTOR * a.z0;   // as AntScope2: |Z| above this is only noise
    QVector<double> x, imp, step, z;
    double zMax = 0;
    for (int i = 0; i < res.length; i += stride) {
        x << i * res.stepM * k;
        const double v = res.impulse[i];
        imp << (std::abs(v) < IMPULSE_GATE ? 0 : v);
        step << res.step[i];
        const double zz = (std::min)(res.z[i], zCap);
        z << zz;
        zMax = (std::max)(zMax, zz);
    }
    m_plot->graph(0)->setData(x, imp);
    m_plot->graph(1)->setData(x, step);
    m_plot->graph(2)->setData(x, z);
    drawComparison();

    m_plot->clearItems();
    m_markItems.clear();
    auto line = [&](double m, const QColor &c, Qt::PenStyle style) {
        QCPItemStraightLine *l = new QCPItemStraightLine(m_plot);
        m_plot->addItem(l);
        l->point1->setCoords(m * k, 0);
        l->point2->setCoords(m * k, 1);
        l->setPen(QPen(c, 1, style));
        l->setProperty("tdrColor", c);
        QCPItemText *t = new QCPItemText(m_plot);
        m_plot->addItem(t);
        t->position->setCoords(m * k, 0.95);
        t->setPositionAlignment(Qt::AlignLeft | Qt::AlignTop);
        t->setText(QString::number(m * k, 'f', 2));
        t->setColor(c);
        t->setProperty("tdrColor", c);
        m_markItems << l << t;
    };
    if (a.end)
        line(a.end->distanceM, COLOR_END, Qt::DashLine);
    if (a.first)
        line(a.first->distanceM, COLOR_FIRST, Qt::DotLine);

    m_plot->legend->setVisible(true);
    m_plot->xAxis->setLabel(metric ? tr("Distance, m") : tr("Distance, ft"));
    m_plot->xAxis->setRange(0, res.rangeM * k);
    m_plot->yAxis->setRange(-1, 1);
    m_plot->yAxis2->setRange(0, (std::max)(2 * a.z0, std::ceil(zMax * 1.05 / 10) * 10));

    // cursor at the cable end; without one at the earlier reflection, else in the middle of the
    // cable (at 0 m it showed the connector: 45-46 Ohm of a UHF adapter on a 50 Ohm cable)
    m_cursor = new QCPItemStraightLine(m_plot);
    m_plot->addItem(m_cursor);
    m_cursor->setPen(QPen(COLOR_CURSOR, 1));
    double markM;
    if (a.end)
        markM = a.end->distanceM;
    else if (a.first)
        markM = a.first->distanceM;
    else if (a.nearEnd)
        markM = 0;
    else
        markM = (lengthHintM > 0 ? (std::min)(lengthHintM, res.rangeM) : res.rangeM) / 2;

    applyColors();
    setCursorM(markM);
}

// ---------------------------------------------------------------- cursor

double CableTdrView::cursorM() const
{
    return (m_a.res && m_cursorIndex >= 0) ? m_cursorIndex * m_a.res->stepM : -1;
}

void CableTdrView::setCursorM(double m)
{
    if (!m_a.res)
        return;
    setCursorIndex(int(std::lround(m / m_a.res->stepM)));
}

QString CableTdrView::unit() const
{
    return m_metric ? tr("m") : tr("ft");
}

void CableTdrView::setCursorIndex(int i)
{
    if (!m_a.res || m_cursor == nullptr || m_stale)
        return;
    const tdr::TdrCalculator::Result &res = *m_a.res;
    i = (std::max)(0, (std::min)(res.length - 1, i));
    m_cursorIndex = i;
    const double k = m_metric ? 1.0 : 1.0 / M_PER_FT;
    const double d = i * res.stepM;
    const double air = d / m_a.vf;
    const double ns = air / tdr::TdrCalculator::C * 1e9;       // time in air, one way
    const double v = res.impulse[i];
    m_cursor->point1->setCoords(d * k, 0);
    m_cursor->point2->setCoords(d * k, 1);
    const QLocale c = QLocale::c();
    m_readout->setText(tr("Distance %1 %7 (in air %2 %7) · time %3 ns    Impulse %4 · step %5 · |Z| %6 Ω")
                               .arg(c.toString(d * k, 'f', 3), c.toString(air * k, 'f', 3), c.toString(ns, 'f', 2),
                                    c.toString(std::abs(v) < IMPULSE_GATE ? 0.0 : v, 'f', 3),
                                    c.toString(res.step[i], 'f', 3), c.toString(res.z[i], 'f', 1), unit()));
    m_plot->replot();
}

void CableTdrView::onMouse(QMouseEvent *e)
{
    // click or drag with the left button; a plain move does not move the cursor
    if (!m_a.res || m_stale || !(e->buttons() & Qt::LeftButton))
        return;
    if (!m_plot->axisRect()->rect().contains(e->pos()))
        return;
    setFocus();
    const double k = m_metric ? 1.0 : 1.0 / M_PER_FT;
    setCursorM(m_plot->xAxis->pixelToCoord(e->pos().x()) / k);
}

void CableTdrView::keyPressEvent(QKeyEvent *e)
{
    if (m_a.res && (e->key() == Qt::Key_Left || e->key() == Qt::Key_Right)) {
        const int step = (e->modifiers() & Qt::ShiftModifier) ? 10 : 1;
        setCursorIndex(m_cursorIndex + (e->key() == Qt::Key_Left ? -step : step));
        return;
    }
    QWidget::keyPressEvent(e);
}

// ---------------------------------------------------------------- zoom

void CableTdrView::onWheel(QWheelEvent *e)
{
    // distance only: both value axes have fixed scales (reflection -1..1, |Z| from 0)
    const double steps = e->angleDelta().y() / 120.0;
    if (steps == 0)
        return;
    const double full = fullRangeShown();
    const QCPRange r = m_plot->xAxis->range();
    const double x0 = qBound(r.lower, m_plot->xAxis->pixelToCoord(e->position().x()), r.upper);
    const double f = std::pow(0.8, steps);              // wheel up: zoom in
    const double k = m_metric ? 1.0 : 1.0 / M_PER_FT;
    const double minSpan = m_a.res ? 20 * m_a.res->stepM * k : full / 100;
    double span = qBound(minSpan, (r.upper - r.lower) * f, full);
    double lower = x0 - (x0 - r.lower) / (r.upper - r.lower) * span;
    lower = qBound(0.0, lower, full - span);
    m_plot->xAxis->setRange(lower, lower + span);
    m_plot->replot();
    e->accept();
}

void CableTdrView::onDoubleClick(QMouseEvent *e)
{
    Q_UNUSED(e)
    m_plot->xAxis->setRange(0, fullRangeShown());
    m_plot->replot();
}

// ---------------------------------------------------------------- comparison

void CableTdrView::drawComparison()
{
    // "before / after" a repair, two cables, one cable from two ends: earlier sweeps as dashed step
    // responses, recalculated with the VF and Z0 of the current result, cut at its range
    while (m_plot->graphCount() > MAIN_GRAPHS)
        m_plot->removeGraph(m_plot->graphCount() - 1);
    if (!m_a.res)
        return;
    const double k = m_metric ? 1.0 : 1.0 / M_PER_FT;
    const double maxShown = m_a.res->rangeM * k;
    for (int n = 0; n < m_refs.size(); n++) {
        const CableTdrRef &ref = m_refs[n];
        const std::optional<tdr::TdrCalculator::Result> rr = tdr::TdrCalculator::compute(
                ref.sweep.f, ref.sweep.r, ref.sweep.x, m_a.vf, m_a.z0, ref.low);
        if (!rr)
            continue;
        const int stride = (std::max)(1, (rr->length + MAX_CHART_POINTS - 1) / MAX_CHART_POINTS);
        QVector<double> x, y;
        for (int i = 0; i < rr->length; i += stride) {
            const double d = i * rr->stepM * k;
            if (d > maxShown)
                break;
            x << d;
            y << rr->step[i];
        }
        if (x.isEmpty())
            continue;
        QCPGraph *g = m_plot->addGraph(m_plot->xAxis, m_plot->yAxis);
        g->setData(x, y);
        g->setName(ref.name);
        QPen pen(m_stale ? COLOR_STALE : refColor(n), REF_PEN_WIDTH, Qt::DashLine);
        g->setPen(pen);
    }
}

bool CableTdrView::keepForComparison(const CableTdrRef &ref)
{
    bool dropped = false;
    if (m_refs.size() >= MAX_REFS) {
        m_refs.removeFirst();
        dropped = true;
    }
    m_refs.append(ref);
    if (m_a.res) {
        drawComparison();
        m_plot->replot();
    }
    return dropped;
}

void CableTdrView::clearComparison()
{
    m_refs.clear();
    drawComparison();
    m_plot->replot();
}
