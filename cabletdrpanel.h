#ifndef CABLETDRPANEL_H
#define CABLETDRPANEL_H

// Cable TDR (TDR_v2): the controls in the right column while the Cable TDR tab is shown (in place
// of frequencies, Run, presets and measurements): cable, length, quality, plan, Measure / Stop,
// progress, result, Find VF. Texts as the Android Cable TDR screen (tdr_strings_en.xml).

#include "tdr/cabletdrsession.h"

#include <QList>
#include <QWidget>

class CableTdrController;
class QCheckBox;
class QComboBox;
class QGroupBox;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;

class CableTdrPanel : public QWidget
{
    Q_OBJECT

public:
    CableTdrPanel(CableTdrController *controller, QWidget *parent = nullptr);

    /** Distances in metres (true) or feet (MainWindow: measureSystemMetric). */
    void setMetric(bool metric);
    bool metric() const { return m_metric; }

    tdr::CableTdrSession::Input input() const;
    /** Length entered, m; -1 when unknown (for the chart cursor without an end). */
    double lengthHintM() const;
    /** The result as shown (for the print header). */
    QString resultText() const;
    /** Cable chosen from the list, empty: own. */
    QString cableName() const;
    /**
     * A sweep opened from a file became the result: its cable (if in the list) or its VF go to
     * the fields, the plan says where it comes from. Returns the Z0 to calculate it with.
     */
    double showOpened(const QString &name, double vf, double z0, const QString &cable);

public slots:
    /** Measure, or Stop while measuring (button, F9). */
    void measureOrStop();
    /** Analyzer connected / disconnected / busy: plan text and button. */
    void refresh();
    /** Names (and colours) of the sweeps kept for comparison; note: one more line (the oldest one dropped). */
    void setComparison(const QStringList &names, const QList<QColor> &colors, const QString &note = QString());

signals:
    /** The result changed (new sweep, 100 kHz point, Find VF): redraw the chart. */
    void resultChanged();
    /** Measure pressed: the result shown is no longer current. */
    void measurementStarted();
    /** Range of the planned sweep, m; -1: unknown length or no analyzer. */
    void plannedRangeChanged(double rangeM);
    void keepForComparisonClicked();
    void clearComparisonClicked();
    void openClicked();
    void saveClicked();

protected:
    void changeEvent(QEvent *e) override;

private slots:
    void onSweepStarted(int points, bool lowPoint);
    void onProgress(int received, int expected);
    void onResultReady();
    void onFinished();
    void onCableChanged(int index);
    void findVf();

private:
    struct Cable {
        QString name;
        double z0 = 50, vf = 0.66;
        bool ideal = false;              // the ideal cables of Settings: names translated
    };
    void retranslate();
    void updateComparisonText();
    void loadCables();
    void loadSettings();
    void saveSettings() const;
    void updatePlan();
    void showResult();
    void updateButtons();
    double lengthM() const;
    double vf() const;
    double z0() const;
    double u(double m) const;            // metres -> shown units
    QString unit() const;
    QString duration(double ms) const;
    QString planText(const tdr::TdrCalculator::Plan &p) const;

    CableTdrController *m_controller;
    QList<Cable> m_cables;               // index 0 of the combo box: own cable
    bool m_metric = true;
    bool m_loading = false;
    bool m_coarse = false;               // the running sweep is the coarse pass
    qint64 m_sweepStartMs = 0;

    QGroupBox *m_cableBox;
    QGroupBox *m_planBox;
    QGroupBox *m_resultBox;
    QGroupBox *m_compareBox;
    QLabel *m_cableLabel;
    QLabel *m_vfLabel;
    QLabel *m_qualityLabel;
    QStringList m_compareNames;
    QList<QColor> m_compareColors;
    QString m_compareNote;
    QLabel *m_lengthLabel;
    QLineEdit *m_length;
    QCheckBox *m_unknown;
    QComboBox *m_cable;
    QLineEdit *m_vf;
    QLabel *m_cableInfo;
    QComboBox *m_quality;
    QLabel *m_plan;
    QPushButton *m_measure;
    QProgressBar *m_progressBar;
    QLabel *m_progress;
    QLabel *m_result;
    QPushButton *m_findVf;
    QPushButton *m_keep;
    QPushButton *m_clearCompare;
    QLabel *m_compare;
    QPushButton *m_open;
    QPushButton *m_save;
    int m_compareCount = 0;
};

#endif // CABLETDRPANEL_H
