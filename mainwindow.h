#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QStyleFactory>
#include <QCheckBox>
#include <QPushButton>
#include <QShortcut>
//#include <analyzer/analyzer.h>
#include <analyzer/analyzerpro.h>
#include <qcustomplot.h>
#include <presets.h>
#include <measurements.h>
#include <analyzer/analyzerdata.h>
#include <screenshot.h>
#include <QTimer>
#include <settings.h>
#include <fqsettings.h>
#include <markers.h>
#include <QSettings>
//#include <QQuickItem>
#include <calibration.h>
#include <print.h>
#include <QJsonObject>
#include <export.h>
#include <ctime>
#include <QTranslator>
#include <updater.h>
#include <antscopeupdatedialog.h>
//#include "ProgressDlg.h"
#include <QTabWidget>
#include "cabletdrcontroller.h"
#include "cabletdrpanel.h"
#include "cabletdrview.h"
#include <qserialport.h>


#define MEASUREMENTS_TABLE_COLUMNS 3
enum {
    COL_VISIBLE,
    COL_NAME,
    COL_MENU

};
#define COL_NAME_WD 150

namespace Ui {
class MainWindow;
}
#define LANGUAGES_QUANTITY 3
static QString languages[LANGUAGES_QUANTITY]={
    "English",
//    "Русский",
    "Українська",
    "日本語"
};

static QString languages_small[LANGUAGES_QUANTITY]={
    "en",
//    "ru",
    "uk",
    "ja"
};


struct MultiTab {
    QList<QString> tabs;
    bool isVisible() { return !tabs.isEmpty(); }
    bool isFull() { return tabs.size() >= 8; }
};

class ElideDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void initStyleOption(QStyleOptionViewItem *option,
                         const QModelIndex &index) const override
    {
        QStyledItemDelegate::initStyleOption(option, index);
        option->textElideMode = Qt::ElideRight;
    }
};

class MainWindow : public QMainWindow
{
    Q_OBJECT

protected:
    void closeEvent(QCloseEvent *event);
    void changeEvent(QEvent* event);

public:
    explicit MainWindow(QWidget *parent = 0);
    ~MainWindow();

    void openFile(QString path);
    QString& lastSavePath() { return m_lastSaveOpenPath; }
    AnalyzerPro* analyzer() { return m_analyzer; }
    bool isMeasuring() { return analyzer()->isMeasuring(); }
    QTabWidget* tabWidget();
\
    static MainWindow* m_mainWindow;
    double m_tdrZRange = 0;
    QSettings* settings() { return m_settings; }
    void closeSettingsDialog();

private:

    QDateTime dtStartMeasurement;

    Ui::MainWindow *ui;
    AnalyzerData *m_analyzerData;
    AnalyzerPro *m_analyzer;
    Screenshot *m_screenshot;

    Presets * m_presets;

    QWidget *m_tab_swr=nullptr;
    QWidget *m_tab_phase=nullptr;
    QWidget *m_tab_rs=nullptr;
    QWidget *m_tab_rp=nullptr;
    QWidget *m_tab_rl=nullptr;
    QWidget *m_tab_tdr=nullptr;
    QWidget *m_tab_cabletdr=nullptr;          // Cable TDR (TDR_v2)
    CableTdrView *m_cableTdrView=nullptr;
    CableTdrController *m_cableTdr=nullptr;
    CableTdrPanel *m_cableTdrPanel=nullptr;
    QString m_cableTdrSweepName;            // legend name of the current sweep ("TDR 10:22:05")
    void updateCableTdrComparison(const QString& note = QString());
    void openCableTdrSweep();
    void printCableTdr();
    /** Print on the Cable TDR tab: only with a result. */
    void updateCableTdrPrintButton();
    void saveCableTdrSweep();
    /** Enabled state of Export / Import / Print / Data from AA before the Cable TDR tab. */
    QList<QPair<QWidget*, bool>> m_cableTdrSavedButtons;
    bool m_cableTdrForcingButtons = false;
    /** While the Cable TDR tab is shown: a button the SWR logic enables (measurementComplete...) is
        remembered as enabled for the other tabs and kept disabled here. */
    void onCableTdrButtonEnabledChange(QWidget* w);
    QWidget *m_tab_s21=nullptr;
    QWidget *m_tab_smith=nullptr;
    QWidget *m_tab_user=nullptr;

    QCustomPlot *m_swrWidget;
    QCustomPlot *m_phaseWidget;
    QCustomPlot *m_rsWidget;
    QCustomPlot *m_rpWidget;
    QCustomPlot *m_rlWidget;
    QCustomPlot *m_tdrWidget;
    QCustomPlot *m_s21Widget;
    QCustomPlot *m_smithWidget;
    QCustomPlot *m_userWidget = nullptr;
    QMap<QString, QCustomPlot *> m_mapWidgets;

    Measurements *m_measurements;
    QVector <QCPAbstractItem*> m_itemRectList;
    Settings *m_settingsDialog;
    Export *m_exportDialog;
    FqSettings *m_fqSettings;
    Markers *m_markers;
    QSettings *m_settings;
    Calibration *m_calibration;

    Print *m_print = nullptr;

    bool m_isContinuos;
    int m_dotsNumber;
    quint64 m_lastEnteredFqFrom=0;
    quint64 m_lastEnteredFqTo=0;
    bool m_fqRestrict = true;

    QString m_lastSaveOpenPath;
    QString m_lastExportImportPath;

    bool m_measureSystemMetric;
    double m_Z0;
    int m_maxMeasurements=5;

//    QTimer *m_redrawTimer;
    QTimer *m_1secTimer;
    QTimer *m_focusDebounceTimer;
    bool m_lastEmittedFocus = true;

    double m_cableVelFactor;
    double m_cableResistance;
    double m_cableLossConductive;
    double m_cableLossDielectric;
    double m_cableLossFqMHz;
    qint32 m_cableLossUnits;
    qint32 m_cableLossAtAnyFq;
    double m_cableLength;
    qint32 m_farEndMeasurement;
    qint32 m_cableIndex;

    bool m_isRange;

    Updater * m_updater;

    AntScopeUpdateDialog * m_updateDialog;

    bool m_deferredUpdate;
    bool m_autoUpdateEnabled;
    bool m_autoFirmwareUpdateEnabled;

    //double m_swrZoomState;
    int m_phaseZoomState;
    int m_rsZoomState;
    int m_rpZoomState;
    int m_rlZoomState;
    int m_tdrZoomState;
    int m_s21ZoomState;
    int m_smithZoomState;
    int m_userZoomState;

    QTranslator *m_qtLanguageTranslator;

    int m_languageNumber;

    bool m_addingMarker;
    bool m_isMouseClick;
    bool m_bInterrupted;
    bool m_selectDeviceDialogOpen = false;
    QMap<QString, QStringList*> m_BandsMap;
    bool m_darkColorTheme = true;
    /** fl_TDRv1_off in AntScope2.ini ([General], default true): the old TDR tab is hidden. */
    bool m_tdrV1Off = true;
    /** A tab that exists but is never shown (S21, User defined outside developer mode, old TDR with fl_TDRv1_off). */
    bool isTabDisabled(const QString& tab_name) const;
    /** F1..F7: switch only to a tab that is shown (Qt makes a hidden tab current and shows its page). */
    void selectTabByKey(int index);
    /** Tooltips "Press Fn" of the tabs shown (F1..F7 go to the n-th tab shown). */
    void updateTabTooltips();
    /** Not offered in the multi-tab menu nor restored into it. */
    bool isTabOutOfMultiTab(const QString& tab_name) const;
    bool isCableTdrTab() const;
    /** The right column: Cable TDR panel on its tab, frequencies / Run / presets / measurements elsewhere. */
    void updateRightPanel();
    /** Graph and markers hints follow the window focus, but not on the Cable TDR tab. */
    void updateHintsFocus();
    QPalette m_lightPalette;

    void setWidgetsSettings();
    bool loadBands();
    void setBands(QCustomPlot * widget, QStringList* bands, double y1, double y2);
    void setBands(QCustomPlot * widget, double y1, double y2);
    void addBand (QCustomPlot * widget, double x1, double x2, double y1, double y2);
    void addBand (QCustomPlot * widget, double x1, double x2, double y1, double y2, QString& name);
    void createTabs (QString sequence);
    void createUserTab();
    void moveEvent(QMoveEvent *);
    void resizeEvent(QResizeEvent *e);
    bool event(QEvent *event);

    void setFqFrom(QString from);
    void setFqFrom(double from);
    void setFqTo(QString to);
    void setFqTo(double to);
    double getFqFrom(void);
    double getFqTo(void);
    bool loadLanguage(QString locale); // locale: en, ukr, ru, jp, etc.
    void saveFile(int row, QString path);
    QCustomPlot* getCurrentPlot();
    void changeFqFrom(bool _backupValue=false);
    void changeFqTo(bool _backupValue=false);
    void autoCalibrate();
    void showErrorPopup(QString text, int msDuration);
    void changeMeasurmentsColor(int _row, QColor& _color);
    void changeColorTheme(bool _dark);
    void getEnteredFq(double& start, double& stop);
    void setChartBackground(QColor color);
    void newSoftwareRequest();
    void setStyles();

signals:
    void reconnectAfterRebootFinished(bool connected, QString license);
    void measure(qint64,qint64,int);
    void measureUser(qint64,qint64,int);
    void measureS21(qint64,qint64,int);
    void measureContinuous(qint64,qint64,int);
    void measureOneFq(QWidget*,qint64,int);
    void currentTab(QString);
    void focus(bool);
    void newCursorFq(double x, int number, int mouseX, int mouseY);
    void newCursorSmithPos(double x, double y, int number);
    void mainWindowPos(int, int);
    void aa30bootFound();
    void updateProgress(int);
    void stopMeasure();
    void isRangeChanged(bool);
    void rescale();

public slots:
    void on_pressF1 ();
    void on_pressF2 ();
    void on_pressF3 ();
    void on_pressF4 ();
    void on_pressF5 ();
    void on_pressF6 ();
    void on_pressF7 ();
    void on_pressEsc();
    void on_pressF9 ();
    void on_pressF10();
    void on_pressDelete();
    void on_pressPlus();
    void on_pressCtrlPlus();
    void on_pressMinus();
    void on_pressCtrlMinus();
    void on_pressCtrlZero();
    void on_pressLeft();
    void on_pressRight();
    void on_pressCtrlC();
    void on_presssCtrlAltShiftM();
    void on_presssCtrlAltShiftN();
    void on_analyzerFound(int index);
    void on_analyzerNameFound(QString name);
    void on_deviceDisconnected();
    void on_mouseWheel_swr(QWheelEvent *e);
    void on_replotY_swr();
    void on_mouseMove_swr(QMouseEvent *);
    void on_mouseWheel_phase(QWheelEvent *e);
    void on_mouseMove_phase(QMouseEvent *);
    void on_mouseWheel_rs(QWheelEvent * e);
    void on_mouseMove_rs(QMouseEvent *);
    void on_mouseWheel_rp(QWheelEvent *e);
    void on_mouseMove_rp(QMouseEvent *);
    void on_mouseWheel_rl(QWheelEvent *e);
    void on_mouseMove_rl(QMouseEvent *);
    void on_mouseWheel_tdr(QWheelEvent *e);
    void on_mouseMove_tdr(QMouseEvent *e);
    void on_mouseMove_smith(QMouseEvent *e);
    void on_mouseWheel_user(QWheelEvent * e);
    void on_mouseMove_user(QMouseEvent *);
    void on_mouseMove_s21(QMouseEvent *);
    void on_singleStart_clicked();
    void on_continuousStartBtn_clicked(bool checked);
    void on_fqSettingsBtn_clicked();
    void on_presetsAddBtn_clicked();
    void on_tableWidget_presets_cellDoubleClicked(int row, int column);
    void on_presetsDeleteBtn_clicked();
    void on_pressetsUpBtn_clicked();
    void on_exportBtn_clicked();
    void on_measurementComplete();
    void on_measurementCompleteNano();
    void on_translate(int number);
    void on_startOneFq(quint64 fq, int dots);
    void on_showNotification(QString msg, QString url);
    void on_selectDeviceDialog();
    void on_refreshConnection();
    /**
     * After a license update the Match restarts on the same USB (7-8 s): poll the HID devices every
     * 0.5 s until one with this serial number is back, connect 1 s after it appeared (as for BLE,
     * no connect while the device is still coming up) and wait for its license. Gives up after 20 s.
     * Ends with reconnectAfterRebootFinished(connected, license read).
     */
    void reconnectAfterReboot(const QString& serial);
    /** Saved window geometry, or the same size on the primary screen if it is on no screen now. */
    QRect visibleGeometry(const QRect& saved) const;

private slots:
    void on_analyzerDataBtn_clicked();
    void on_tabWidget_currentChanged(int index);
    void on_screenshotAA_clicked();
    void on_settingsBtn_clicked();
    void on_dotsNumberChanged(int number);
    void on_measurmentsDeleteBtn_clicked();
    void on_tableWidget_measurments_cellClicked(int row, int column);
    void on_tableWidget_measurments_cellDoubleClicked(int row, int column);
    void on_screenshot_clicked();
    void on_printBtn_clicked();
    void on_measurmentsSaveBtn_clicked();
    void on_measurementsOpenBtn_clicked();
    void on_measurementsClearBtn_clicked(bool);
    void on_importBtn_clicked();
    void on_changeMeasureSystemMetric (bool state);
    void on_Z0Changed(double _Z0);
    void updateGraph ();
    void on_settingsParamsChanged();
    void on_limitsBtn_clicked(bool checked);
    void on_rangeBtn_clicked(bool checked);
    void on_lineEdit_fqFrom_editingFinished();
    void on_lineEdit_fqTo_editingFinished();
    void resizeWnd(void);
    void on_downloadAfterClosing();
    void on_firmwareAutoUpdateStateChanged( bool state);
    void on_antScopeAutoUpdateStateChanged( bool state);
    void on_1secTimerTick();
    void onFocusDebounceTimeout();
    void on_calibrationChanged();
    void on_SaveFile(int row, QString path);
    void on_mouseDoubleClick(QMouseEvent* e);
    void onCustomContextMenuRequested(const QPoint&);
    void onCreateMarker(const QPoint& pos);
    void onCreateMarker(QAction*);
    void on_bandChanged(QString);
    void onSpinChanged(int value);
    void calibrationToggled(bool checked);
    void on_dataChanged(qint64 _center_khz, qint64 _range_khz, qint32 _dots);
    void on_importFinished(double _fqMin, double _fqMax);
    void onFullRange(bool);
    void onMeasurementError();
    void on_tableWidgetMeasurmentsContextMenu(const QPoint& pos);

    // multi-tab
#ifndef NO_MULTITAB
private:
    QWidget *m_tab_multi=nullptr;
    MultiTab m_multiTabData;

protected:
    void showMultiTab();
    void toMultiTab(int tab_index);
    void fromMultiTab(int tab_index);
    QMenu& menuMultiTab(QMenu& menu);
    void buildMultiTabLayout();
    void restoreMultitab(const QString& tabs);

public:
    void replot_multiTab();
    QCustomPlot* plotForTab(const QString& tab);
    const QList<QString>& multiTabs() { return m_multiTabData.tabs; }
#endif
};



#endif // MAINWINDOW_H
