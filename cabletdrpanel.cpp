// Cable TDR (TDR_v2): the controls of the right column. See cabletdrpanel.h.

#include "cabletdrpanel.h"

#include "cabletdrcontroller.h"
#include "settings.h"
#include "style.h"

#include <QCheckBox>
#include <QAbstractItemView>
#include <QComboBox>
#include <QDateTime>
#include <QDoubleValidator>
#include <QFile>
#include <QFontMetrics>
#include <QFormLayout>
#include <QGroupBox>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QTextStream>
#include <QVBoxLayout>
#include <cmath>

using tdr::CableTdrSession;
using tdr::TdrCalculator;

extern int g_showMessageBox(QWidget *parent, QMessageBox::Icon icon, QString title, QString text,
                            QMessageBox::StandardButtons buttons = QMessageBox::Ok,
                            QMessageBox::StandardButton defaultButton = QMessageBox::NoButton); // main.cpp

namespace {
const double M_PER_FT = 0.3048;

double parseNumber(const QString &text, double def)
{
    QString s = text.trimmed();
    s.replace(',', '.');
    bool ok = false;
    const double v = QLocale::c().toDouble(s, &ok);
    return ok ? v : def;
}

QString number(double v, int decimals)
{
    return QLocale::c().toString(v, 'f', decimals);
}
}

CableTdrPanel::CableTdrPanel(CableTdrController *controller, QWidget *parent)
    : QWidget(parent)
    , m_controller(controller)
{
    setObjectName(QStringLiteral("cableTdrPanel"));
    // the width of the right column (groupBox_Fq ... groupBox_Measure in mainwindow.ui)
    setMinimumWidth(230);
    setMaximumWidth(270);
    setStyleSheet(Style::groupBox() + Style::lineEdit() + Style::checkBox() + Style::label()
                  + Style::comboBox() + Style::progressBar() + Style::pushButton());
    QVBoxLayout *main = new QVBoxLayout(this);
    main->setContentsMargins(0, 0, 0, 0);

    QGroupBox *cableBox = m_cableBox = new QGroupBox(this);
    // the form in a box layout: the wrapped cable info below it gets its height
    // (a spanning row of QFormLayout did not grow when the text got longer, e.g. in Ukrainian)
    QVBoxLayout *cableLayout = new QVBoxLayout(cableBox);
    cableLayout->setContentsMargins(9, 20, 9, 9);   // below the group title, as mainwindow.ui
    QFormLayout *form = new QFormLayout();
    form->setContentsMargins(0, 0, 0, 0);
    cableLayout->addLayout(form);
    m_lengthLabel = new QLabel(cableBox);
    m_length = new QLineEdit(cableBox);
    m_length->setValidator(new QDoubleValidator(0, 100000, 3, m_length));
    m_unknown = new QCheckBox(cableBox);
    QHBoxLayout *lengthRow = new QHBoxLayout();
    lengthRow->addWidget(m_length);
    lengthRow->addWidget(m_unknown);
    form->addRow(m_lengthLabel, lengthRow);
    m_cable = new QComboBox(cableBox);
    m_cable->setMaxVisibleItems(20);     // as the cable list in Settings
    m_cableLabel = new QLabel(cableBox);
    form->addRow(m_cableLabel, m_cable);
    m_vf = new QLineEdit(cableBox);
    m_vf->setValidator(new QDoubleValidator(0.1, 1.0, 3, m_vf));
    m_vfLabel = new QLabel(cableBox);
    form->addRow(m_vfLabel, m_vf);
    m_cableInfo = new QLabel(cableBox);
    m_cableInfo->setWordWrap(true);
    m_quality = new QComboBox(cableBox);
    m_quality->addItems({QString(), QString(), QString()});   // texts: retranslate()
    m_qualityLabel = new QLabel(cableBox);
    form->addRow(m_qualityLabel, m_quality);
    cableLayout->addWidget(m_cableInfo);
    main->addWidget(cableBox);

    QGroupBox *planBox = m_planBox = new QGroupBox(this);
    QVBoxLayout *planLayout = new QVBoxLayout(planBox);
    planLayout->setContentsMargins(9, 20, 9, 9);   // below the group title, as mainwindow.ui
    m_plan = new QLabel(planBox);
    m_plan->setWordWrap(true);
    planLayout->addWidget(m_plan);
    main->addWidget(planBox);

    m_measure = new QPushButton(this);
    m_measure->setObjectName(QStringLiteral("cableTdrMeasure"));
    m_measure->setMinimumHeight(40);
    QFont f = m_measure->font();
    f.setBold(true);
    f.setPointSizeF(f.pointSizeF() + 1);
    m_measure->setFont(f);
    main->addWidget(m_measure);
    m_progressBar = new QProgressBar(this);
    m_progressBar->setTextVisible(false);
    m_progressBar->setMaximumHeight(8);
    m_progress = new QLabel(this);
    main->addWidget(m_progressBar);
    main->addWidget(m_progress);
    m_progressBar->hide();
    m_progress->hide();

    QGroupBox *resultBox = m_resultBox = new QGroupBox(this);
    QVBoxLayout *resultLayout = new QVBoxLayout(resultBox);
    resultLayout->setContentsMargins(9, 20, 9, 9);   // below the group title, as mainwindow.ui
    m_result = new QLabel(resultBox);
    m_result->setWordWrap(true);
    QFont rf = m_result->font();             // the answer of the tab: bold
    rf.setBold(true);
    m_result->setFont(rf);
    m_result->setTextInteractionFlags(Qt::TextSelectableByMouse);
    resultLayout->addWidget(m_result);
    m_findVf = new QPushButton(resultBox);
    resultLayout->addWidget(m_findVf);
    main->addWidget(resultBox);

    QGroupBox *compareBox = m_compareBox = new QGroupBox(this);
    QVBoxLayout *compareLayout = new QVBoxLayout(compareBox);
    compareLayout->setContentsMargins(9, 20, 9, 9);   // below the group title, as mainwindow.ui
    QHBoxLayout *compareButtons = new QHBoxLayout();
    m_keep = new QPushButton(compareBox);
    m_clearCompare = new QPushButton(compareBox);
    compareButtons->addWidget(m_keep);
    compareButtons->addWidget(m_clearCompare);
    compareLayout->addLayout(compareButtons);
    m_compare = new QLabel(compareBox);
    m_compare->setWordWrap(true);
    m_compare->setTextFormat(Qt::RichText);
    compareLayout->addWidget(m_compare);
    main->addWidget(compareBox);

    QHBoxLayout *fileRow = new QHBoxLayout();
    m_open = new QPushButton(this);
    m_save = new QPushButton(this);
    fileRow->addWidget(m_open);
    fileRow->addWidget(m_save);
    main->addLayout(fileRow);
    main->addStretch(1);

    // on the combo boxes themselves, as Settings: the list (a separate popup) takes this style
    m_cable->setStyleSheet(Style::comboBox());
    m_quality->setStyleSheet(Style::comboBox());

    loadCables();
    retranslate();
    loadSettings();

    connect(m_measure, &QPushButton::clicked, this, &CableTdrPanel::measureOrStop);
    connect(m_findVf, &QPushButton::clicked, this, &CableTdrPanel::findVf);
    connect(m_keep, &QPushButton::clicked, this, &CableTdrPanel::keepForComparisonClicked);
    connect(m_clearCompare, &QPushButton::clicked, this, &CableTdrPanel::clearComparisonClicked);
    connect(m_open, &QPushButton::clicked, this, &CableTdrPanel::openClicked);
    connect(m_save, &QPushButton::clicked, this, &CableTdrPanel::saveClicked);
    connect(m_cable, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &CableTdrPanel::onCableChanged);
    connect(m_unknown, &QCheckBox::toggled, this, [this](bool on) {
        m_length->setEnabled(!on);
        updatePlan();
    });
    connect(m_length, &QLineEdit::textChanged, this, &CableTdrPanel::updatePlan);
    connect(m_vf, &QLineEdit::textChanged, this, &CableTdrPanel::updatePlan);
    connect(m_quality, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &CableTdrPanel::updatePlan);

    connect(m_controller, &CableTdrController::sweepStarted, this, &CableTdrPanel::onSweepStarted);
    connect(m_controller, &CableTdrController::progress, this, &CableTdrPanel::onProgress);
    connect(m_controller, &CableTdrController::resultReady, this, &CableTdrPanel::onResultReady);
    connect(m_controller, &CableTdrController::finished, this, &CableTdrPanel::onFinished);

    setMetric(true);
    showResult();
    setComparison({}, {});
}

void CableTdrPanel::changeEvent(QEvent *e)
{
    QWidget::changeEvent(e);
    if (e->type() == QEvent::LanguageChange)
        retranslate();
}

void CableTdrPanel::retranslate()
{
    // the language can change while AntScope2 runs (Settings): every text set here or recomputed
    m_cableBox->setTitle(tr("Cable"));
    m_unknown->setText(tr("unknown"));
    m_cableLabel->setText(tr("Cable"));
    m_vfLabel->setText(tr("VF"));
    m_qualityLabel->setText(tr("Quality"));
    m_quality->setItemText(0, tr("Fast"));
    m_quality->setItemText(1, tr("Normal"));
    m_quality->setItemText(2, tr("Fine"));
    m_quality->setItemData(0, tr("Fast: up to 256 points"), Qt::ToolTipRole);
    m_quality->setItemData(1, tr("Normal: up to 512 points"), Qt::ToolTipRole);
    m_quality->setItemData(2, tr("Fine: up to 1000 points (longer sweep)"), Qt::ToolTipRole);
    m_planBox->setTitle(tr("Plan"));
    m_resultBox->setTitle(tr("Result"));
    // no OSL calibration, as AntScope for Android / iOS: the reference plane is the connector
    m_resultBox->setToolTip(tr("Distances are measured from the analyzer connector"));
    m_findVf->setText(tr("Find VF"));
    m_compareBox->setTitle(tr("Comparison"));
    m_keep->setText(tr("Keep"));
    m_keep->setToolTip(tr("Keep for comparison: the sweep stays on the chart as a dashed step response "
                          "(up to %1, recalculated with the current VF)").arg(3));
    m_clearCompare->setText(tr("Clear"));
    m_clearCompare->setToolTip(tr("Clear comparison"));
    m_open->setText(tr("Open"));
    m_open->setToolTip(tr("Open sweep… (.asd from AntScope2, AntScope for Android or iOS)"));
    m_save->setText(tr("Save"));
    m_save->setToolTip(tr("Save the sweep as .asd: it opens here, in the AntScope2 measurements "
                          "and in AntScope for Android / iOS"));
    // own and ideal cables: the first entries of the list
    if (m_cable->count() > 0)
        m_cable->setItemText(0, tr("— own (enter VF) —"));
    for (int i = 1; i < m_cables.size() && i <= 4; i++) {
        if (m_cables[i].ideal) {
            m_cables[i].name = tr("Ideal %1-Ohm cable").arg(QLocale::c().toString(m_cables[i].z0));
            m_cable->setItemText(i, m_cables[i].name);
        }
    }
    if (!m_loading) {
        m_lengthLabel->setText(tr("Length, %1").arg(unit()));
        onCableChanged(m_cable->currentIndex());
        updatePlan();
        showResult();
        updateComparisonText();
    }
}

// ---------------------------------------------------------------- inputs

void CableTdrPanel::loadCables()
{
    // the list of the Cable tab of Settings: name, R0, VF, losses... (UTF-16, ';' comments)
    m_cable->clear();
    m_cables.clear();
    m_cable->addItem(tr("— own (enter VF) —"));
    m_cables.append(Cable());
    // the same list as the Cable tab of Settings: its ideal cables first, then cables.txt
    for (double z : {50.0, 75.0, 25.0, 37.5}) {
        Cable c;
        c.name = tr("Ideal %1-Ohm cable").arg(QLocale::c().toString(z));
        c.ideal = true;
        c.z0 = z;
        c.vf = 0.66;
        m_cables.append(c);
        m_cable->addItem(c.name);
    }
    QFile file(Settings::programDataPath("cables.txt"));
    if (!file.open(QIODevice::ReadOnly))
        return;
    QTextStream in(&file);
    in.setAutoDetectUnicode(true);
    while (!in.atEnd()) {
        const QString line = in.readLine().trimmed();
        if (line.isEmpty() || line.startsWith(';'))
            continue;
        const QStringList p = line.split(',');
        if (p.size() < 7)
            continue;
        Cable c;
        c.name = p.mid(0, p.size() - 6).join(',').trimmed();
        bool ok1 = false, ok2 = false;
        c.z0 = p.at(p.size() - 6).trimmed().toDouble(&ok1);
        c.vf = p.at(p.size() - 5).trimmed().toDouble(&ok2);
        if (!ok1 || !ok2 || c.name.isEmpty() || c.vf <= 0 || c.vf > 1 || c.z0 <= 0)
            continue;
        m_cables.append(c);
        m_cable->addItem(c.name);
    }
    // the drop-down list as wide as its longest name (the box itself is as wide as the column)
    int widest = 0;
    const QFontMetrics fm(m_cable->view()->font());
    for (int i = 0; i < m_cable->count(); i++)
        widest = (std::max)(widest, fm.horizontalAdvance(m_cable->itemText(i)));
    m_cable->view()->setMinimumWidth(widest + 40);   // text, padding of the style, scroll bar
}

void CableTdrPanel::loadSettings()
{
    m_loading = true;
    QSettings s(Settings::setIniFile(), QSettings::IniFormat);
    s.beginGroup("CableTdr");
    const double len = s.value("lengthM", 25.0).toDouble();
    m_unknown->setChecked(s.value("unknown", false).toBool());
    m_length->setEnabled(!m_unknown->isChecked());
    m_quality->setCurrentIndex(qBound(0, s.value("quality", 1).toInt(), 2));
    const QString cable = s.value("cable", QString()).toString();
    const double vf = s.value("vf", 0.66).toDouble();
    s.endGroup();
    int idx = 0;
    for (int i = 1; i < m_cables.size(); i++)
        if (m_cables[i].name == cable)
            idx = i;
    m_cable->setCurrentIndex(idx);
    onCableChanged(idx);
    if (idx == 0)
        m_vf->setText(number(vf, 3));
    m_length->setText(number(u(len), 2));
    m_loading = false;
}

void CableTdrPanel::saveSettings() const
{
    QSettings s(Settings::setIniFile(), QSettings::IniFormat);
    s.beginGroup("CableTdr");
    s.setValue("lengthM", lengthM());
    s.setValue("unknown", m_unknown->isChecked());
    s.setValue("quality", m_quality->currentIndex());
    s.setValue("cable", m_cable->currentIndex() > 0 ? m_cables[m_cable->currentIndex()].name : QString());
    s.setValue("vf", vf());
    s.endGroup();
}

void CableTdrPanel::setMetric(bool metric)
{
    const double len = lengthM();
    m_metric = metric;
    m_lengthLabel->setText(tr("Length, %1").arg(unit()));
    const bool loading = m_loading;
    m_loading = true;
    m_length->setText(number(u(len), 2));
    m_loading = loading;
    updatePlan();
    showResult();
}

void CableTdrPanel::onCableChanged(int index)
{
    const bool own = index <= 0 || index >= m_cables.size();
    m_vf->setReadOnly(!own);
    if (!own) {
        const Cable &c = m_cables[index];
        m_vf->setText(number(c.vf, 3));
        m_cableInfo->setText(tr("Z0 %1 Ω · VF %2").arg(number(c.z0, 0), number(c.vf, 3)));
    } else {
        m_cableInfo->setText(tr("Own cable: Z0 50 Ω, VF entered here or found with Find VF."));
    }
    updatePlan();
}

double CableTdrPanel::lengthM() const
{
    const double v = parseNumber(m_length->text(), 25.0);
    return m_metric ? v : v * M_PER_FT;
}

double CableTdrPanel::vf() const
{
    const double v = parseNumber(m_vf->text(), 0.66);
    return (v >= 0.1 && v <= 1.0) ? v : 0.66;
}

double CableTdrPanel::z0() const
{
    const int i = m_cable->currentIndex();
    return (i > 0 && i < m_cables.size()) ? m_cables[i].z0 : TdrCalculator::Z0_DEVICE;
}

double CableTdrPanel::u(double m) const
{
    return m_metric ? m : m / M_PER_FT;
}

QString CableTdrPanel::unit() const
{
    return m_metric ? tr("m") : tr("ft");
}

double CableTdrPanel::lengthHintM() const
{
    return m_unknown->isChecked() ? -1 : lengthM();
}

CableTdrSession::Input CableTdrPanel::input() const
{
    CableTdrSession::Input in;
    in.unknownLength = m_unknown->isChecked();
    in.lengthM = lengthM();
    in.vf = vf();
    in.z0 = z0();
    in.quality = m_quality->currentIndex();
    return in;
}

// ---------------------------------------------------------------- plan

QString CableTdrPanel::duration(double ms) const
{
    const double s = ms / 1000.0;
    if (s < 90)
        return tr("%1 s").arg(int(std::ceil(s)));
    return tr("%1 min").arg(number(s / 60.0, 1));
}

QString CableTdrPanel::planText(const TdrCalculator::Plan &p) const
{
    // effective resolution with the Hamming window is about 1.5 times the grid step
    QString s = tr("Range %1 %3 · resolution ≈ %2 %3")
            .arg(number(u(p.rangeM), 1), number(u(1.5 * p.resolutionM), 2), unit());
    const int points = p.intervals + 1;
    s += "\n" + tr("%1 points · ≈ %2").arg(points).arg(duration(points * m_controller->msPerPoint()));
    if (p.rangeExtended) {
        s += "\n" + tr("Range extended to keep at least %1 points").arg(TdrCalculator::MIN_POINTS);
    } else if (p.bandLimited) {
        // a lower quality asking at least as many intervals gives the very same sweep
        int same = -1;
        for (int q = 0; q < m_quality->currentIndex(); q++)
            if (CableTdrSession::QUALITY_INTERVALS[q] >= p.intervals) {
                same = q;
                break;
            }
        s += "\n" + (same < 0 ? tr("Resolution is limited by the analyzer frequency")
                              : tr("As in %1 mode: analyzer frequency limit").arg(m_quality->itemText(same)));
    }
    if (p.rangeLimited)
        s += "\n" + tr("Longer than the analyzer can measure");
    return s;
}

void CableTdrPanel::updatePlan()
{
    if (m_loading)
        return;
    if (m_controller->busy())
        return;                      // the plan of the running sweep stays
    double plannedRange = -1;
    switch (m_controller->canStart()) {
    case CableTdrController::Blocked::NoAnalyzer:
        m_plan->setText(tr("No analyzer connected."));
        break;
    case CableTdrController::Blocked::NotSupported:
        m_plan->setText(tr("Cable TDR is not available for NanoVNA."));
        break;
    default:
        if (m_unknown->isChecked()) {
            m_plan->setText(tr("First the cable end is found, then a fine pass"));
        } else {
            const CableTdrSession::Input in = input();
            const bool mismatched = std::abs(in.z0 - TdrCalculator::Z0_DEVICE) > 2;
            const TdrCalculator::Plan p = CableTdrSession::makePlan(
                    m_controller->device(), in.vf, (std::max)(CableTdrSession::MIN_LENGTH_M, in.lengthM),
                    CableTdrSession::QUALITY_INTERVALS[in.quality], mismatched);
            m_plan->setText(planText(p));
            plannedRange = p.rangeM;
        }
        break;
    }
    if (plannedRange <= 0 && !m_unknown->isChecked()) {
        // no analyzer: the range the length asks for (1.25 L, at least L + 3 m)
        const double len = lengthM();
        plannedRange = (std::max)(len * CableTdrSession::RANGE_MARGIN, len + CableTdrSession::MIN_MARGIN_M);
    }
    emit plannedRangeChanged(plannedRange);
    updateButtons();
}

void CableTdrPanel::refresh()
{
    updatePlan();
    updateButtons();
}

void CableTdrPanel::updateButtons()
{
    const bool busy = m_controller->busy();
    m_measure->setText(busy ? tr("Stop") : tr("Measure"));
    // the main button of the tab: bright blue (as the checked buttons of AntScope2), orange as Stop
    m_measure->setStyleSheet(busy
        ? QStringLiteral("QPushButton#cableTdrMeasure {background-color: rgb(230, 120, 30); color: white; "
                         "border-radius: 5px; border: 2px solid rgb(255, 160, 80); padding: 5px;} "
                         "QPushButton#cableTdrMeasure:pressed {background-color: rgb(190, 90, 20);}")
        : QStringLiteral("QPushButton#cableTdrMeasure {background-color: rgb(1, 140, 220); color: white; "
                         "border-radius: 5px; border: 2px solid rgb(1, 178, 255); padding: 5px;} "
                         "QPushButton#cableTdrMeasure:pressed {background-color: rgb(1, 100, 200);} "
                         "QPushButton#cableTdrMeasure:disabled {background-color: rgb(2, 9, 12); color: gray; "
                         "border: 2px solid rgb(86, 105, 158);}"));
    m_measure->setToolTip(busy ? tr("Stop the measurement (F9)") : tr("Measure the cable (F9)"));
    m_measure->setEnabled(busy || m_controller->canStart() == CableTdrController::Blocked::None);
    m_findVf->setEnabled(!busy && m_controller->session().hasResult());
    m_keep->setEnabled(!busy && m_controller->session().hasResult());
    m_clearCompare->setEnabled(m_compareCount > 0);
    m_open->setEnabled(!busy);
    m_save->setEnabled(!busy && m_controller->session().hasResult() && !m_controller->session().sweep().f.empty());
    for (QWidget *w : {static_cast<QWidget *>(m_unknown), static_cast<QWidget *>(m_cable),
                       static_cast<QWidget *>(m_vf), static_cast<QWidget *>(m_quality)})
        w->setEnabled(!busy);
    m_length->setEnabled(!busy && !m_unknown->isChecked());
}

// ---------------------------------------------------------------- measurement

void CableTdrPanel::measureOrStop()
{
    if (m_controller->busy()) {
        m_controller->stop();
        return;
    }
    saveSettings();
    m_result->setText(m_unknown->isChecked() ? tr("Looking for the cable end…") : QString());
    if (!m_controller->start(input()))
        refresh();
    else
        emit measurementStarted();
    updateButtons();
}

void CableTdrPanel::onSweepStarted(int points, bool lowPoint)
{
    m_coarse = m_controller->session().state() == CableTdrSession::State::Coarse;
    m_sweepStartMs = QDateTime::currentMSecsSinceEpoch();
    if (!lowPoint)
        m_plan->setText(planText(m_controller->session().request().plan));
    m_progressBar->setRange(0, points);
    m_progressBar->setValue(0);
    m_progressBar->setVisible(!lowPoint);
    m_progress->setVisible(!lowPoint);
    onProgress(0, points);
    updateButtons();
}

void CableTdrPanel::onProgress(int received, int expected)
{
    if (m_controller->session().request().lowPoint)
        return;
    m_progressBar->setValue(received);
    QString s = m_coarse ? tr("Looking for the end: %1 / %2").arg(received).arg(expected)
                         : tr("Measuring: %1 / %2").arg(received).arg(expected);
    if (received >= 10 && received < expected) {
        const double perPoint = double(QDateTime::currentMSecsSinceEpoch() - m_sweepStartMs) / received;
        s += tr(" · ≈ %1 left").arg(duration(perPoint * (expected - received)));
    }
    m_progress->setText(s);
}

void CableTdrPanel::onResultReady()
{
    showResult();
    emit resultChanged();
}

void CableTdrPanel::onFinished()
{
    m_progressBar->hide();
    m_progress->hide();
    const CableTdrSession &s = m_controller->session();
    if (s.state() == CableTdrSession::State::Failed) {
        m_result->setText(tr("Too few points for TDR: %1 (at least %2)")
                                  .arg(s.failedPoints()).arg(TdrCalculator::MIN_POINTS));
    } else if (m_unknown->isChecked() && s.foundLengthM() > 0) {
        // remember the found length: the next sweep can go straight to the fine pass
        m_loading = true;
        m_length->setText(number(u(s.foundLengthM()), 2));
        m_loading = false;
        saveSettings();
        showResult();
    } else if (!s.hasResult()) {
        m_result->clear();
    }
    updateButtons();
    updatePlan();
}

void CableTdrPanel::showResult()
{
    const CableTdrSession &s = m_controller->session();
    const CableTdrSession::Analysis &a = s.analysis();
    updateButtons();
    if (!a.res) {
        if (!m_controller->busy())
            m_result->setText(tr("Run a measurement first"));
        return;
    }
    const double vfUsed = a.vf;
    if (!a.end) {
        m_result->setText(a.nearEnd
                ? tr("The end is closer than %1 %2: shorter than this analyzer resolves at this range")
                          .arg(number(u(a.skipM), 2), unit())
                : tr("No clear reflection: the end is matched or the loss is too high. "
                     "To find VF, leave the cable end open or short it."));
        return;
    }
    QString kind;
    switch (a.end->termination) {
    case TdrCalculator::Termination::OPEN: kind = tr("OPEN"); break;
    case TdrCalculator::Termination::SHORT: kind = tr("SHORT"); break;
    case TdrCalculator::Termination::LOAD: kind = tr("load"); break;
    default: kind = tr("complex: C, L or antenna"); break;
    }
    const QString gamma = (a.end->gamma >= 0 ? "+" : "") + number(a.end->gamma, 2);
    QString text = (a.end->goodForVf ? tr("Cable end: %1 %5 (%2, Γ %3) · in air %4 %5")
                                     : tr("Reflection: %1 %5 (%2, Γ %3) · in air %4 %5"))
            .arg(number(u(a.end->distanceM), 2), kind, gamma, number(u(a.end->distanceM / vfUsed), 2), unit());
    if (a.first) {
        const QString change = (a.first->change >= 0 ? "+" : "") + number(a.first->change, 2);
        text = tr("Earlier reflection: %1 %4 (step %2) · in air %3 %4")
                       .arg(number(u(a.first->distanceM), 2), change,
                            number(u(a.first->distanceM / vfUsed), 2), unit())
                + "\n" + text;
    }
    m_result->setText(text);
}

// ---------------------------------------------------------------- Find VF

void CableTdrPanel::findVf()
{
    const CableTdrSession::Analysis &a = m_controller->session().analysis();
    if (!a.res) {
        g_showMessageBox(this, QMessageBox::Information, tr("Find VF"), tr("Run a measurement first"));
        return;
    }
    if (!a.end || !a.end->goodForVf) {
        g_showMessageBox(this, QMessageBox::Information, tr("Find VF"),
                                 tr("Find VF needs the cable end OPEN or SHORT: disconnect the load or "
                                    "antenna and measure again."));
        return;
    }
    bool ok = false;
    const double known = QInputDialog::getDouble(this, tr("Find VF"),
            tr("Known cable length, %1 (end OPEN or SHORT):").arg(unit()),
            u(lengthM()), 0.01, 100000, 3, &ok);
    if (!ok || known <= 0)
        return;
    const double knownM = m_metric ? known : known * M_PER_FT;
    const double newVf = TdrCalculator::velocityFactor(a.vf, knownM, a.end->distanceM);
    if (!(newVf > 0.1 && newVf <= 1.0)) {
        g_showMessageBox(this, QMessageBox::Warning, tr("Find VF"), tr("VF = %1 is not possible: check the length.")
                                                          .arg(number(newVf, 3)));
        return;
    }
    QMessageBox box(QMessageBox::Question, tr("Find VF"),
                    tr("VF = %1 (was %2)\nLength measured with the old VF: %3 %4")
                            .arg(number(newVf, 3), number(a.vf, 3), number(u(a.end->distanceM), 2), unit()),
                    QMessageBox::Cancel, this);
    box.setStyleSheet(Style::messageBox());
    QPushButton *apply = box.addButton(tr("Apply"), QMessageBox::AcceptRole);
    box.exec();
    if (box.clickedButton() != apply)
        return;
    // the cable becomes "own" with the VF found; the same sweep is calculated again
    m_loading = true;
    m_cable->setCurrentIndex(0);
    onCableChanged(0);
    m_vf->setText(number(newVf, 3));
    m_length->setText(number(known, 2));
    m_loading = false;
    saveSettings();
    m_controller->session().recompute(newVf, z0());
    showResult();
    updatePlan();
    emit resultChanged();
}

// ---------------------------------------------------------------- comparison

void CableTdrPanel::setComparison(const QStringList &names, const QList<QColor> &colors, const QString &note)
{
    m_compareNames = names;
    m_compareColors = colors;
    m_compareNote = note;
    updateComparisonText();
}

void CableTdrPanel::updateComparisonText()
{
    const QStringList &names = m_compareNames;
    const QList<QColor> &colors = m_compareColors;
    const QString &note = m_compareNote;
    m_compareCount = names.size();
    QStringList lines;
    for (int i = 0; i < names.size(); i++)
        lines << QString("<span style=\"color:%1; font-weight:bold\">&#9644;&#9644;</span> %2")
                         .arg(colors.value(i).name(), names[i].toHtmlEscaped());
    if (lines.isEmpty())
        lines << tr("Keep a sweep to compare it with the next ones");
    if (!note.isEmpty())
        lines << "<i>" + note.toHtmlEscaped() + "</i>";
    m_compare->setText(lines.join("<br>"));
    updateButtons();
}

// ---------------------------------------------------------------- files

QString CableTdrPanel::resultText() const
{
    return m_result->text();
}

QString CableTdrPanel::cableName() const
{
    const int i = m_cable->currentIndex();
    return (i > 0 && i < m_cables.size()) ? m_cables[i].name : QString();
}

double CableTdrPanel::showOpened(const QString &name, double vf, double z0, const QString &cable)
{
    m_loading = true;
    int idx = 0;
    for (int i = 1; i < m_cables.size() && !cable.isEmpty(); i++)
        if (m_cables[i].name == cable)
            idx = i;
    m_cable->setCurrentIndex(idx);
    onCableChanged(idx);
    if (idx == 0 && vf > 0.1 && vf <= 1.0)
        m_vf->setText(number(vf, 3));
    m_loading = false;
    m_plan->setText(tr("Opened: %1").arg(name));
    showResult();
    updateButtons();
    // Z0 of the list entry, else the one saved with the sweep, else 50 Ohm
    return idx > 0 ? m_cables[idx].z0 : (z0 > 0 ? z0 : TdrCalculator::Z0_DEVICE);
}
