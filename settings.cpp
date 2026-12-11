#include "settings.h"
#include "privacyconsentdialog.h"
#include "ui_settings.h"
#include "popupindicator.h"
#include "analyzer/customanalyzer.h"
#include "editbandsdialog.h"
#include "mainwindow.h"
#include "appregistrationdialog.h"
#include "inforequestdialog.h"
#include "style.h"
#include "filedialog.h"
#include <QFile>          //20260930_vn : для migrateLegacyIniFile()

extern int g_showMessageBox(QWidget* parent, QMessageBox::Icon icon,
                            QString title, QString text,
                            QMessageBox::StandardButtons buttons = QMessageBox::Ok,
                            QMessageBox::StandardButton defaultButton = QMessageBox::NoButton);
extern bool g_developerMode;
extern int g_maxMeasurements; // see measurements.cpp
extern QString appendSpaces(const QString& number);
extern bool g_tlsAvailable;   //20260930_vn : see main.cpp
int Settings::m_serialIndex = 0;
bool Settings::m_licenseUpdateBlocked = false;

//20260930_vn : єдине місце з поясненням, чому мережеві функції недоступні.
// Повертає true, якщо виклик треба перервати. Іконка Information, а не Warning:
// це не помилка, а недоступна необов'язкова функція — усе інше працює.
static bool tlsUnavailableNotice(QWidget *parent)
{
    if (g_tlsAvailable)
        return false;

    QString text = QObject::tr(
        "Registration and license update require a secure connection, "
        "which is not available on this system.\n\n"
        "All measurement, calibration, file and device functions "
        "work normally and are not affected.");
#ifdef Q_OS_LINUX
    text += QObject::tr(
        "\n\nThe Linux build of this version requires an older system "
        "cryptographic library than the one installed. Support for current "
        "distributions will be added in a future release.");
#endif
    g_showMessageBox(parent, QMessageBox::Information,
                     QObject::tr("Registration unavailable"), text);
    return true;
}

void showPortInfo(const QSerialPortInfo& info)
{
    QString desc = info.description();
    QString manufacturer = 	info.manufacturer() ;
    QString portName =	info.portName() ;
    quint16 productIdentifier =	info.productIdentifier() ;
    QString serialNumber =	info.serialNumber() ;
    QString systemLocation = 	info.systemLocation() ;
    quint16 vendorIdentifier = info.vendorIdentifier();

    qDebug() << portName;
    qDebug() << "  description" << desc;
    qDebug() << "  manufacturer" << manufacturer;
    qDebug() << "  productIdentifier" << productIdentifier;
    qDebug() << "  vendorIdentifier" << vendorIdentifier;
    qDebug() << "  serialNumber" << serialNumber;
    qDebug() << "  systemLocation" << systemLocation;
}

void showPortReDeviceInfo(const ReDeviceInfo& info)
{
    qDebug() << "PortReDeviceInfo:";
    qDebug() << "  portName" << info.portName();
    qDebug() << "  manufacturer" << info.externalSerial(info);
    qDebug() << "  PID" << info.pid();
    qDebug() << "  VID" << info.vid();
    qDebug() << "  serial" << info.serial();
    qDebug() << "  systemName" << info.systemName();
}

Settings::Settings(QWidget *parent) :
    QDialog(parent),
    ui(new Ui::Settings),
    m_analyzer(NULL),
    m_calibration(NULL),
    m_isComplete(false),
    m_generalTimer(NULL),
    m_markersHintEnabled(true),
    m_graphHintEnabled(true),
    m_graphBriefHintEnabled(true),
    m_onlyOneCalib(false),
    m_metricChecked(false),
    m_farEndMeasurement(0),
    m_licenseAgent(this)
{
    ui->setupUi(this);

    connect(&m_licenseAgent, &LicenseAgent::registered, this, [=](){
        ui->pushButtonAntscope->setText(tr("Change application registration"));
    });
    PopUpIndicator::setIndicatorVisible(false);

//    QString style = "QPushButton:disabled{"
//                        "background-color: rgb(59, 59, 59);"
//                        "color: rgb(119, 119, 119);}";
    QString style;

    style = Style::checkBox();
    ui->graphHintCheckBox->setStyleSheet(style);

    style= Style::pushButton();
    ui->openOpenFileBtn->setStyleSheet(style);
    ui->shortOpenFileBtn->setStyleSheet(style);
    ui->loadOpenFileBtn->setStyleSheet(style);

    ui->openOpenFileBtn->setVisible(false);
    ui->shortOpenFileBtn->setVisible(false);
    ui->loadOpenFileBtn->setVisible(false);

    ui->openCalibBtn->setStyleSheet(style);
    ui->shortCalibBtn->setStyleSheet(style);
    ui->loadCalibBtn->setStyleSheet(style);
    ui->calibWizard->setStyleSheet(style);
    ui->exportBtn->setStyleSheet(style);

    connect(ui->connectSerialBtn, &QPushButton::clicked, this, [=]() {
        MainWindow::m_mainWindow->on_selectDeviceDialog();
        accept();
    });

//    style = "QGroupBox {border: 2px solid rgb(100,100,100); margin-top: 1ex;}";
//    style += "QGroupBox::title {color: rgb(1, 178, 255);}";
    style = Style::groupBox();
    ui->groupBox_1->setStyleSheet(style);
    ui->groupBox_10->setStyleSheet(style);
    ui->groupBox_11->setStyleSheet(style);
    ui->groupBox_3->setStyleSheet(style);
    ui->groupBox_4->setStyleSheet(style);
    ui->groupBox_5->setStyleSheet(style);
    ui->groupBox_6->setStyleSheet(style);
    ui->groupBox_8->setStyleSheet(style);
    ui->groupBox_9->setStyleSheet(style);
    ui->groupBox_7->setStyleSheet(style);

    style = Style::label();
    style += Style::lineEdit();
    setStyleSheet(style);
    ui->lineEdit_systemImpedance->setStyleSheet(style);
    ui->velocityFactor->setStyleSheet(style);
    ui->cableLen->setStyleSheet(style);
    ui->cableR0->setStyleSheet(style);
    ui->conductiveLoss->setStyleSheet(style);
    ui->dielectricLoss->setStyleSheet(style);
    ui->atMHz->setStyleSheet(style);

    style = Style::checkBox();
    ui->checkBoxBandName->setStyleSheet(style);
    ui->graphBriefHintCheckBox->setStyleSheet(style);
    ui->graphHintCheckBox->setStyleSheet(style);
    ui->markersHintCheckBox->setStyleSheet(style);
    ui->measureSystemAmerican->setStyleSheet(style);
    ui->measureSystemMetric->setStyleSheet(style);

    style = Style::spinBox();
    ui->spinBoxMeasurements->setStyleSheet(style);

    style = Style::comboBox();
    ui->cableComboBox->setStyleSheet(style);
    ui->languageComboBox->setStyleSheet(style);
    ui->bandsCombobox->setStyleSheet(style);
    ui->cableLossComboBox->setStyleSheet(style);

    style = Style::radioButton();
    ui->atFq->setStyleSheet(style);
    ui->anyFq->setStyleSheet(style);

    style = Style::toolButton();
    ui->editBandsBtn->setStyleSheet(style);

    ui->browseLine->setText(tr("Choose file"));
    ui->updateProgressBar->hide();
    ui->checkUpdatesBtn->setEnabled(false);

    ui->openProgressBar->hide();
    ui->shortProgressBar->hide();
    ui->loadProgressBar->hide();

    // 20261125_it : a calibration step (500 points on a Match: minutes) could not be stopped
    // other than by pulling the USB cable. Cancel stops the analyzer and the step.
    m_cancelCalibBtn = new QPushButton(tr("Cancel"), ui->calibWizard->parentWidget());
    m_cancelCalibBtn->setStyleSheet(ui->calibWizard->styleSheet());
    m_cancelCalibBtn->setMinimumHeight(24);
    m_cancelCalibBtn->hide();
    if (QBoxLayout* box = qobject_cast<QBoxLayout*>(ui->calibWizard->parentWidget()->layout()))
        box->insertWidget(box->indexOf(ui->calibWizard) + 1, m_cancelCalibBtn);
    connect(m_cancelCalibBtn, &QPushButton::clicked, this, [this]() {
        emit cancelCalibration();
        on_calibrationStopped(QString());   // also when no step was running yet
    });

    QString path = Settings::setIniFile();
    m_settings = new QSettings(path, QSettings::IniFormat);
    m_settings->beginGroup("Settings");

    m_markersHintEnabled = m_settings->value("markersHintEnabled", true).toBool();
    m_graphHintEnabled = m_settings->value("graphHintEnabled", true).toBool();
    m_graphBriefHintEnabled = m_settings->value("graphBriefHintEnabled", true).toBool();
    m_restrictFq = m_settings->value("restrictFq", true).toBool();

    bool dark = m_settings->value("darkColorTheme", true).toBool();
    if (dark)
        ui->radioButtonDark->setChecked(true);
    else
        ui->radioButtonLight->setChecked(true);

    ui->radioButtonDark->hide();
    ui->radioButtonLight->hide();

    connect(ui->radioButtonDark, &QRadioButton::toggled, this, [this](bool checked) {
        m_settings->beginGroup("Settings");
        m_settings->setValue("darkColorTheme", checked);
        m_settings->endGroup();
    });

    QString strColor = m_settings->value("chart-background", "#ffffff").toString();
    ui->bkgButton->setStyleSheet("QToolButton{background-color: " + strColor + ";}");
    connect(ui->bkgButton, &QToolButton::clicked, [=]() {
        showColorDialog();
    });

    ui->tabWidget->setCurrentIndex(m_settings->value("currentIndex",0).toInt());
    ui->markersHintCheckBox->setChecked(m_markersHintEnabled);
    ui->graphHintCheckBox->setChecked(m_graphHintEnabled);
    ui->graphBriefHintCheckBox->setChecked(m_graphBriefHintEnabled);

    ui->spinBoxMeasurements->setValue(g_maxMeasurements);
    // TODO developer(?)
    ui->fqRestrictCheckBox->setChecked(g_developerMode ? m_restrictFq : true);
    if (!g_developerMode) {
        ui->fqRestrictCheckBox->setVisible(false);
    }
    // ///
    ui->checkBoxBandName->setChecked(m_settings->value("show-band-name", false).toBool());
    m_settings->endGroup();

    connect(ui->lineEdit_systemImpedance, &QLineEdit::editingFinished, this, &Settings::on_systemImpedance);

    ui->cableComboBox->addItem(tr("Change parameters or choose from list..."));
    ui->cableComboBox->setMaxVisibleItems(20);

    connect(ui->lineEditMin, &QLineEdit::editingFinished, this, &Settings::on_fqMinFinished);
    connect(ui->lineEditMax, &QLineEdit::editingFinished, this, &Settings::on_fqMaxFinished);

    ui->lineEditPoints->setText("500");
    connect(ui->lineEditPoints, &QLineEdit::editingFinished, this, &Settings::on_PointsFinished);
    connect(ui->exportBtn, &QPushButton::clicked, this, &Settings::on_exportCableSettings);

    connect(ui->editBandsBtn, &QToolButton::clicked, [=]() {
        EditBandsDialog dlg(this);
        dlg.exec();
        if (dlg.changed()) {
            emit reloadBands(ui->bandsCombobox->currentText());
        }
    });
    connect(ui->checkBoxBandName, &QCheckBox::clicked, [=](bool checked) {
        m_settings->beginGroup("Settings");
        m_settings->setValue("show-band-name", checked);
        m_settings->endGroup();

        emit reloadBands(ui->bandsCombobox->currentText());
    });
    //{
    // TODO Bug #2247: update doesn't work from Antscope2
    ui->tabWidget->removeTab(4);
    //}

    if (!g_developerMode) {
        ui->tabWidget->removeTab(3);
    } else {
        initCustomizeTab();
    }

    QString cablesPath = Settings::programDataPath("cables.txt");
    openCablesFile(cablesPath);
    vnn_FormOn = true;//vnn_01
    connect(ui->closeBtn, &QPushButton::clicked, this, [=]() {
        vnn_FormOn = false;//vnn_01
        MainWindow::m_mainWindow->closeSettingsDialog();
    });
    ui->closeBtn->setFocus();

    m_settings->beginGroup("Mainwindow");
    QString email = m_settings->value("eMail", "").toString();
    m_licenseAgent.setEmail(email);
    QString user = m_settings->value("userName", "").toString();
    m_licenseAgent.setUserName(user);
    m_settings->endGroup();
    if (!email.isEmpty()) {
        ui->pushButtonAntscope->setText(tr("Change application registration"));
    }
    //20260930_vn : кнопку не вимикаємо — вимкнена не дає кліку, а отже й пояснення
    if (!g_tlsAvailable) {
        ui->pushButtonAntscope->setToolTip(
            tr("Requires a secure connection, not available on this system"));
    }
    connect(ui->pushButtonAntscope, &QPushButton::clicked, this, [email,user, this]() {
        //20260930_vn : перевірка ПЕРЕД питанням про реєстрацію, інакше користувач
        // відповість «так» і лише потім дізнається, що це неможливо
        if (tlsUnavailableNotice(this))
            return;
        m_settings->beginGroup("Mainwindow");
        QString _mail = m_settings->value("eMail", "").toString();
        QString _user = m_settings->value("userName", "").toString();
        bool remind = m_settings->value("remind", true).toBool();
        if (_mail.isEmpty() && remind) {
            if (g_showMessageBox(this, QMessageBox::Question, tr("Register application"),
                                      tr("Do you want to register the application?"), QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes) {
                on_registerApplication();
            } else {
                if (g_showMessageBox(this, QMessageBox::Question, tr("Registration"),
                                          tr("Remind later?"), QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes) {
                    m_settings->setValue("remind", true);
                } else {
                    m_settings->setValue("remind", false);
                }
            }
        }
        else {
            on_registerApplication(_user, _mail);
        }
        m_settings->endGroup();
    });

    if (MainWindow::m_mainWindow->analyzer()->getModelString().contains("Match")) {
        connect(MainWindow::m_mainWindow->analyzer(), &AnalyzerPro::signalMatch_12Received, this, [=](QByteArray data){
            m_licenseAgent.requestStatus_B16(data);
        });
        connect(MainWindow::m_mainWindow->analyzer(), &AnalyzerPro::signalMatch_Profile_B16Received, this, [=](QByteArray data){
            m_licenseAgent.requestInfo_B16(data);
        });
        ui->groupBoxLicense->show();

        connect(&m_licenseAgent, &LicenseAgent::updateBlocked, this, [=](){
            m_licenseUpdateBlocked = true;
            ui->pushButtonUpdate->setEnabled(false);
        });
        connect(ui->pushButtonDevice, &QPushButton::clicked, this, [=]() {
            if (tlsUnavailableNotice(this))   //20260930_vn
                return;
            QString serial_number = MainWindow::m_mainWindow->analyzer()->getSerialNumber();
            QString device_name = MainWindow::m_mainWindow->analyzer()->getModelString();
            QString license = MainWindow::m_mainWindow->analyzer()->getLicense();

            InfoRequestDialog dlg(device_name, serial_number, license, this);
//            if (dlg.exec() == QDialog::Rejected)
//                return;
            m_licenseAgent.registerDevice(device_name, serial_number, dlg.license());
        });
        connect(ui->pushButtonUpdate, &QPushButton::clicked, this, [=]() {
            if (tlsUnavailableNotice(this))   //20260930_vn
                return;
            m_licenseAgent.updateLicense();
        });
        connect(ui->pushButtonUserData, &QPushButton::clicked, this, [=]() {
            if (tlsUnavailableNotice(this))   //20260930_vn
                return;
            m_licenseAgent.updateUserData();
        });
        ui->pushButtonUpdate->setEnabled(!m_licenseUpdateBlocked);
    }

    QString model = MainWindow::m_mainWindow->analyzer()->getModelString();
    int type = MainWindow::m_mainWindow->analyzer()->connectionType();
    qInfo() << "######### " << model << type;
    if (!model.contains("Match")) {
        ui->groupBoxLicense->hide();
    } else if (type == ReDeviceInfo::BLE) {
        ui->groupBoxLicense->hide();
    }
}

Settings::~Settings()
{
    double Z0 = ui->lineEdit_systemImpedance->text().toDouble();
    if((Z0 > 0) && (Z0 <= 1000))
    {
        emit Z0Changed(Z0);
    }

    m_licenseAgent.closeModeless();
    CustomAnalyzer::save();

    g_maxMeasurements = ui->spinBoxMeasurements->value();

    m_settings->beginGroup("Settings");
    m_settings->setValue("markersHintEnabled", m_markersHintEnabled);
    m_settings->setValue("graphHintEnabled", m_graphHintEnabled);
    m_settings->setValue("graphBriefHintEnabled", m_graphBriefHintEnabled);
    m_settings->setValue("restrictFq", m_restrictFq);
    m_settings->setValue("maxMeasurements", g_maxMeasurements);
    m_settings->setValue("darkColorTheme", ui->radioButtonDark->isChecked());

    m_settings->setValue("currentIndex",ui->tabWidget->currentIndex());
    m_settings->setValue("show-band-name", ui->checkBoxBandName->isChecked());
    m_settings->endGroup();

    // auto calibration
    m_settings->beginGroup("Auto-calibration");
    m_settings->setValue("cable_length_min", ui->lineEditMinLength->text().toDouble());
    m_settings->setValue("cable_length_max", ui->lineEditMaxLength->text().toDouble());
    m_settings->setValue("cable_length_steps", ui->lineEditStepLength->text().toDouble());
    m_settings->setValue("cable_res_min", ui->lineEditMinR->text().toDouble());
    m_settings->setValue("cable_res_max", ui->lineEditMaxR->text().toDouble());
    m_settings->setValue("cable_res_steps", ui->lineEditStepR->text().toDouble());
    m_settings->endGroup();

    m_settings->beginGroup("MainWindow");
    m_settings->setValue("measureSystemMetric", m_metricChecked);
    m_settings->endGroup();

    if(m_analyzer != NULL)
    {
        m_analyzer->setIsMeasuring(false);
    }

    if(m_generalTimer)
    {
        m_generalTimer->stop();
        delete m_generalTimer;
        m_generalTimer = NULL;
    }
    emit paramsChanged();

    delete ui;
}

void Settings::setZ0(double _Z0)
{
    ui->lineEdit_systemImpedance->setText(QString::number(_Z0));
}


void Settings::on_browseBtn_clicked()
{
    // TODO obsolete
    /*
    QFileInfo info;
    QString path;
    QString fileName = QFileDialog::getOpenFileName(this, tr("Open firmware file"),
                                                 "","*.bin");
    m_path = fileName;
    ui->browseLine->setText(fileName);

    if (!fileName.isEmpty()) {

        info.setFile(fileName);
        path = info.absolutePath();
        m_isComplete = m_analyzer->checkFile(m_path);
        if (m_isComplete) {
            m_pathToFw = fileName;
            ui->updateBtn->setEnabled(true);
        }
    } else {
        ui->browseLine->setText(tr("Choose file"));
        m_isComplete = false;
    }
    */
}

void Settings::on_checkUpdatesBtn_clicked()
{
    ui->checkUpdatesBtn->setText(tr("Checking"));
    if(m_generalTimer)
    {
        m_generalTimer->stop();
        delete m_generalTimer;
    }
    m_generalTimer = new QTimer(this);
    connect(m_generalTimer, SIGNAL(timeout()), this, SLOT(on_generalTimerTick()));
    m_generalTimer->start(200);
    emit checkUpdatesBtn();
}

void Settings::on_generalTimerTick()
{
    static qint32 state = 0;
    static qint32 ticks = 0;
    ticks++;
    if(ticks >= 25)
    {
        ui->checkUpdatesBtn->setText(tr("Check Updates"));
        ticks = 0;
        m_generalTimer->stop();
        return;
    }
    QString strChecking = tr("Checking");
    switch(state)
    {
    case 0 :
        state++;
        ui->checkUpdatesBtn->setText(strChecking);
        break;
    case 1 :
        state++;
        ui->checkUpdatesBtn->setText(strChecking + ".");
        break;
    case 2 :
        state++;
        ui->checkUpdatesBtn->setText(strChecking + "..");
        break;
    case 3 :
        state = 0;
        ui->checkUpdatesBtn->setText(strChecking + "...");
        break;
    default:
        state = 0;
        break;
    }
}

void Settings::setAnalyzer(AnalyzerPro * analyzer)
{
    if(analyzer)
    {
        m_analyzer = analyzer;
        ReDeviceInfo::InterfaceType type = analyzer->connectionType();
        setConnectButtonText(!(type == ReDeviceInfo::Serial || type == ReDeviceInfo::NANO || type == ReDeviceInfo::BT));
        qint32 num =  m_analyzer->getModel();
        //if(num != 0)
        if (true)
        {
            ui->checkUpdatesBtn->setEnabled(true);
            ui->analyzerModelLabel->setText(m_analyzer->getModelString());
            ui->serialLabel->setText(m_analyzer->getSerialNumber());
            QString version = QString::number(m_analyzer->getVersion());
            if(version.length() == 3)
            {
                version.insert(1,".");
            }
            ui->versionLabel->setText(version);
        }else
        {
            ui->checkUpdatesBtn->setEnabled(false);
            m_analyzer->on_disconnectDevice();
            findBootloader();
        }
    }
}

void Settings::setCalibration(Calibration * calibration)
{
    if (!calibration || !calibration->isAnalyzerConnected()) {
        ui->tabWidget->setTabVisible(1, false);
        return;
    }
    if(calibration)
    {
        calibration->init(calibration->getSerial());
        ui->tabWidget->setTabVisible(1, true);
        m_calibration = calibration;
        ui->labelCalibrationPath->setText(m_calibration->getCalibrationPath());
        ui->labelOpenState->setText(m_calibration->getOpenFileName());
        ui->labelShortState->setText(m_calibration->getShortFileName());
        ui->labelLoadState->setText(m_calibration->getLoadFileName());
        ui->lineEditPoints->setText(QString::number(m_calibration->dotsNumber()));

        if(m_calibration->getCalibrationPerformed())
        {
            if(m_calibration->getCalibrationEnabled())
            {
                emit calibrationEnabled(true);
            }
            else
            {
                emit calibrationEnabled(false);
            }
        }
    }
}

void Settings::setGraphHintChecked(bool checked)
{
    ui->graphHintCheckBox->setChecked(checked);
}

void Settings::setGraphBriefHintChecked(bool checked)
{
    ui->graphBriefHintCheckBox->setChecked(checked);
}

void Settings::setMarkersHintChecked(bool checked)
{
    ui->markersHintCheckBox->setChecked(checked);
}

#ifdef NEW_ANALYZER
void Settings::findBootloader (void)
{
    // obsolete
}
#else
void Settings::findBootloader (void)
{
    static qint32 counter = 0;
    QList<ReDeviceInfo> list;
    list = ReDeviceInfo::availableDevices(ReDeviceInfo::Serial);
    for(int n = 0; n < list.length(); ++n)
    {
        QString name = ReDeviceInfo::deviceName(list.at(n));
        for(int i = QUANTITY-1; i > 0; i--)
        {
            if(names[i].indexOf(name) >= 0 )
            {
                m_analyzer->setComAnalyzerFound(true);
                m_analyzer->setAnalyzerModel(i);
                m_analyzer->openComPort(list.at(n).portName(),115200);
                ui->analyzerModelLabel->setText(name);
                ui->checkUpdatesBtn->setEnabled(true);
                break;
            }
        }
    }
    if (list.length() == 0)
    {
        int model = m_analyzer->getHidModel();
        if( model != 0)
        {
            m_analyzer->setHidAnalyzerFound(true);
            m_analyzer->setAnalyzerModel(model);
            ui->analyzerModelLabel->setText(names[model]);
            ui->checkUpdatesBtn->setEnabled(true);
        }else
        {
            counter++;
            if(counter < 5)
            {
                QTimer::singleShot(300,this, SLOT(findBootloader()));
            }
            ui->checkUpdatesBtn->setEnabled(false);
        }
    }
    if((m_analyzer->getAnalyzerModel() == 0) && (counter == 5))
    {
        counter = 0;
        QTimer::singleShot( 1, m_analyzer, SLOT(on_findAA30ZERO()));
    }
}
#endif

void Settings::on_autoUpdatesCheckBox_clicked(bool checked)
{
    emit autoUpdatesCheckBox(checked);
}

void Settings::on_updateBtn_clicked()
{
    ui->updateBtn->setEnabled(false);
    ui->updateBtn->setText("Updating...");
    ui->updateProgressBar->show();
    emit updateBtn(m_pathToFw);
}

void Settings::on_percentChanged(qint32 percent)
{
    if(percent == 100)
    {
        ui->updateBtn->setText("Update");
        ui->updateBtn->setEnabled(true);
        ui->updateProgressBar->hide();
        ui->updateProgressBar->setValue(0);
    }
    ui->updateProgressBar->setValue(percent);
}

void Settings::on_graphHintCheckBox_clicked(bool checked)
{
    emit graphHintChecked(checked);
    m_graphHintEnabled = checked;
}

void Settings::on_graphBriefHintCheckBox_clicked(bool checked)
{
    emit graphBriefHintChecked(checked);
    m_graphBriefHintEnabled = checked;
}

void Settings::on_markersHintCheckBox_clicked(bool checked)
{
    emit markersHintChecked(checked);
    m_markersHintEnabled = checked;
}

void Settings::on_fqRestrictCheckBox_clicked(bool checked)
{
    emit fqRestrictChecked(!checked);
    m_restrictFq = !checked;
    m_settings->setValue("restrictFq", m_restrictFq);
}

void Settings::on_calibWizard_clicked()
{
    enableButtons(false);
    // 20261125_it : Ok and Cancel - with Ok alone, closing the message (x, Esc) also
    // answered Ok and the sweep started
    if (g_showMessageBox(this, QMessageBox::Information, tr("Open"),
                         tr("Please connect OPEN standard and press OK."),
                         QMessageBox::Ok | QMessageBox::Cancel, QMessageBox::Ok) != QMessageBox::Ok) {
        on_calibrationStopped(QString());
        return;
    }
    emit startCalibration();
}

void Settings::on_percentCalibrationChanged(qint32 state, qint32 percent)
{
    switch (state) {
    case 1:
        ui->openProgressBar->setValue(percent);
        if(percent == 100)
        {
            if(m_onlyOneCalib)
            {
                ui->openProgressBar->hide();
                ui->labelOpenState->setText("cal_open.s1p");
                m_onlyOneCalib = false;
                enableButtons(true);
            }
        }else
        {
            ui->openProgressBar->show();
        }
        break;
    case 2:
        ui->shortProgressBar->show();
        ui->shortProgressBar->setValue(percent);
        if(percent == 100)
        {
            if(m_onlyOneCalib)
            {
                ui->shortProgressBar->hide();
                ui->labelShortState->setText("cal_short.s1p");
                m_onlyOneCalib = false;
                enableButtons(true);
            }
        }
        break;
    case 3:
        ui->loadProgressBar->show();
        ui->loadProgressBar->setValue(percent);
        if(percent == 100)
        {
            if(m_onlyOneCalib)
            {
                ui->loadProgressBar->hide();
                ui->labelLoadState->setText("cal_load.s1p");
                m_onlyOneCalib = false;
            }else
            {
                ui->openProgressBar->hide();
                ui->shortProgressBar->hide();
                ui->loadProgressBar->hide();
                ui->labelOpenState->setText("cal_open.s1p");
                ui->labelShortState->setText("cal_short.s1p");
                ui->labelLoadState->setText("cal_load.s1p");
            }
            enableButtons(true);
        }
        break;
    default:
        break;
    }
}

void Settings::on_openCalibBtn_clicked()
{
    enableButtons(false);
    m_onlyOneCalib = true;
    PopUpIndicator::hideIndicator();
    if (g_showMessageBox(NULL, QMessageBox::Information, tr("Open"),
                         tr("Please connect OPEN standard and press OK."),
                         QMessageBox::Ok | QMessageBox::Cancel, QMessageBox::Ok) == QMessageBox::Ok)
        emit startCalibrationOpen();
    else
        on_calibrationStopped(QString());   // closed the message: the buttons stayed disabled
}

void Settings::on_shortCalibBtn_clicked()
{
    enableButtons(false);
    m_onlyOneCalib = true;
    PopUpIndicator::hideIndicator();
    if (g_showMessageBox(NULL, QMessageBox::Information, tr("Short"),
                         tr("Please connect SHORT standard and press OK."),
                         QMessageBox::Ok | QMessageBox::Cancel, QMessageBox::Ok) != QMessageBox::Ok) {
        on_calibrationStopped(QString());   // the result was ignored: the sweep always started
        return;
    }
    emit startCalibrationShort();
}

void Settings::on_loadCalibBtn_clicked()
{
    enableButtons(false);
    m_onlyOneCalib = true;
    PopUpIndicator::hideIndicator();
    if (g_showMessageBox(NULL, QMessageBox::Information, tr("Load"),
                         tr("Please connect LOAD standard and press OK."),
                         QMessageBox::Ok | QMessageBox::Cancel, QMessageBox::Ok) != QMessageBox::Ok) {
        on_calibrationStopped(QString());   // the result was ignored: the sweep always started
        return;
    }
    emit startCalibrationLoad();
}


void Settings::enableButtons(bool enabled)
{
    ui->openOpenFileBtn->setEnabled(enabled);
    ui->openCalibBtn->setEnabled(enabled);
    ui->shortOpenFileBtn->setEnabled(enabled);
    ui->shortCalibBtn->setEnabled(enabled);
    ui->loadOpenFileBtn->setEnabled(enabled);
    ui->loadCalibBtn->setEnabled(enabled);

    ui->calibWizard->setEnabled(enabled);
    if (m_cancelCalibBtn != nullptr)
        m_cancelCalibBtn->setVisible(!enabled);
}

void Settings::on_calibrationStopped(QString reason)
{
    m_onlyOneCalib = false;
    ui->openProgressBar->hide();
    ui->shortProgressBar->hide();
    ui->loadProgressBar->hide();
    enableButtons(true);
    if (!reason.isEmpty())
        g_showMessageBox(this, QMessageBox::Warning, tr("Calibration"), reason);
}

void Settings::on_openOpenFileBtn_clicked()
{
    QString dir = localDataPath("Calibration");
    QString path = FileDialog::getOpenFileName(this, tr("Open 'open calibration' file"),
                                                dir,"*.s1p");
    QStringList list;
    list = path.split("/");
    if(list.length() == 1)
    {
        list.clear();
        list = path.split("\\");
    }
    ui->labelOpenState->setText(list.last());
    emit openOpenFile(path);
}

void Settings::on_shortOpenFileBtn_clicked()
{
    QString dir = localDataPath("Calibration");
    QString path = FileDialog::getOpenFileName(this, tr("Open 'short calibration' file"),
                                             dir,"*.s1p");
    QStringList list;
    list = path.split("/");
    if(list.length() == 1)
    {
        list.clear();
        list = path.split("\\");
    }
    ui->labelShortState->setText(list.last());

    emit shortOpenFile(path);
}

void Settings::on_loadOpenFileBtn_clicked()
{
    QString dir = localDataPath("Calibration");
    QString path = FileDialog::getOpenFileName(this, tr("Open 'load calibration' file"),
                                                dir,"*.s1p");
    QStringList list;
    list = path.split("/");
    if(list.length() == 1)
    {
        list.clear();
        list = path.split("\\");
    }
    ui->labelLoadState->setText(list.last());
    emit loadOpenFile(path);
}

void Settings::setMeasureSystemMetric(bool state)
{
    ui->measureSystemMetric->setChecked(state);
    m_metricChecked = state;

    ui->measureSystemAmerican->setChecked(!state);
    m_americanChecked = !state;
}

void Settings::on_measureSystemMetric_clicked(bool checked)
{
    if(!checked)
    {
        if(m_metricChecked)
        {
            ui->measureSystemMetric->setChecked(true);
        }else
        {
            m_metricChecked = checked;
        }
    }else
    {
        emit changeMeasureSystemMetric(checked);
        m_metricChecked = checked;
        m_americanChecked = !checked;
        ui->measureSystemAmerican->setChecked(!checked);
    }
}

void Settings::on_measureSystemAmerican_clicked(bool checked)
{
    if(!checked)
    {
        if(m_americanChecked)
        {
            ui->measureSystemAmerican->setChecked(true);
        }else
        {
            m_americanChecked = checked;
        }
    }else
    {
        emit changeMeasureSystemMetric(!checked);
        m_americanChecked = checked;
        m_metricChecked = !checked;
        ui->measureSystemMetric->setChecked(!checked);
    }
}

void Settings::on_doNothingBtn_clicked(bool checked)
{
    if( !checked )
    {
        if(m_farEndMeasurement == 0)
        {
            ui->doNothingBtn->setChecked(true);
        }
    }else
    {
        m_farEndMeasurement = 0;
        ui->addCableBtn->setChecked(false);
        ui->subtractCableBtn->setChecked(false);
        emit paramsChanged();
        cableActionEnableButtons(false);
    }
}

void Settings::on_subtractCableBtn_clicked(bool checked)
{
    if( !checked )
    {
        if(m_farEndMeasurement == 1)
        {
            ui->subtractCableBtn->setChecked(true);
        }
    }else
    {
        m_farEndMeasurement = 1;
        ui->addCableBtn->setChecked(false);
        ui->doNothingBtn->setChecked(false);
        emit paramsChanged();
        cableActionEnableButtons(true);
    }
}

void Settings::on_addCableBtn_clicked(bool checked)
{
    if( !checked )
    {
        if(m_farEndMeasurement == 2)
        {
            ui->addCableBtn->setChecked(true);
        }
    }else
    {
        m_farEndMeasurement = 2;
        ui->subtractCableBtn->setChecked(false);
        ui->doNothingBtn->setChecked(false);
        emit paramsChanged();
        cableActionEnableButtons(true);
    }
}

void Settings::cableActionEnableButtons(bool enabled)
{
    ui->cableR0->setEnabled(enabled);
    ui->cableLossComboBox->setEnabled(enabled);
    ui->cableLen->setEnabled(enabled);
    ui->conductiveLoss->setEnabled(enabled);
    ui->dielectricLoss->setEnabled(enabled);
    ui->atFq->setEnabled(enabled);
    ui->anyFq->setEnabled(enabled);
}


//Cable-------------------------------------------------------------------------
void Settings::setCableVelFactor(double value)
{
    ui->velocityFactor->setText(QString::number(value,'f',2));
}
double Settings::getCableVelFactor(void)const
{
    return ui->velocityFactor->text().toDouble();
}
//------------------------------------------------------------------------------
void Settings::setCableResistance(double value)
{
    ui->cableR0->setText(QString::number(value));
}
double Settings::getCableResistance(void)const
{
    return ui->cableR0->text().toDouble();
}
//------------------------------------------------------------------------------
void Settings::setCableLossConductive(double value)
{
    ui->conductiveLoss->setText(QString::number(value));
}
double Settings::getCableLossConductive(void)const
{
    return ui->conductiveLoss->text().toDouble();
}
//------------------------------------------------------------------------------
void Settings::setCableLossDielectric(double value)
{
    ui->dielectricLoss->setText(QString::number(value));
}
double Settings::getCableLossDielectric(void)const
{
    return ui->dielectricLoss->text().toDouble();
}
//------------------------------------------------------------------------------
void Settings::setCableLossFqMHz(double value)
{
    ui->atMHz->setText(QString::number(value));
}
double Settings::getCableLossFqMHz(void)const
{
    return ui->atMHz->text().toDouble();
}
//------------------------------------------------------------------------------
void Settings::setCableLossUnits(int value)
{
    ui->cableLossComboBox->setCurrentIndex(value);
}
int Settings::getCableLossUnits(void)const
{
    return ui->cableLossComboBox->currentIndex();
}
//------------------------------------------------------------------------------
void Settings::setCableLossAtAnyFq(bool value)
{
    if(value)
    {
        ui->anyFq->setChecked(value);
    }else
    {
        ui->atFq->setChecked(!value);
    }
}
bool Settings::getCableLossAtAnyFq(void)const
{
    return ui->anyFq->isChecked();
}
//------------------------------------------------------------------------------
void Settings::setCableLength(double value)
{
    ui->cableLen->setText(QString::number(value));
}
double Settings::getCableLength(void)const
{
    return ui->cableLen->text().toDouble();
}
//------------------------------------------------------------------------------
void Settings::setCableFarEndMeasurement(int value)
{
    m_farEndMeasurement = value;
    if(m_farEndMeasurement == 0)
    {
        ui->doNothingBtn->setChecked(true);
        cableActionEnableButtons(false);
    }else if(m_farEndMeasurement == 1)
    {
        ui->subtractCableBtn->setChecked(true);
    }else if(m_farEndMeasurement == 2)
    {
        ui->addCableBtn->setChecked(true);
    }
}
int Settings::getCableFarEndMeasurement(void)const
{
    return m_farEndMeasurement;
}
//------------------------------------------------------------------------------
void Settings::setCableIndex(int value)
{
    if(value >= 0)
        ui->cableComboBox->setCurrentIndex(value);
}
int Settings::getCableIndex(void)const
{
    return ui->cableComboBox->currentIndex();
}
//------------------------------------------------------------------------------


void Settings::openCablesFile(QString path)
{
    m_cablesList.clear();

    ui->cableComboBox->addItem(tr("Ideal 50-Ohm cable"));
    m_cablesList.append(tr("Ideal 50-Ohm cable, 50, 0.66, 0.0, 0.0, 0, 0"));
    ui->cableComboBox->addItem(tr("Ideal 75-Ohm cable"));
    m_cablesList.append(tr("Ideal 75-Ohm cable, 75, 0.66, 0.0, 0.0, 0, 0"));
    ui->cableComboBox->addItem(tr("Ideal 25-Ohm cable"));
    m_cablesList.append(tr("Ideal 25-Ohm cable, 25, 0.66, 0.0, 0.0, 0, 0"));
    ui->cableComboBox->addItem(tr("Ideal 37.5-Ohm cable"));
    m_cablesList.append(tr("Ideal 37.5-Ohm cable, 37.5, 0.66, 0.0, 0.0, 0, 0"));

    if (path.isEmpty())
        return;

    QFile file(path);
    bool res = file.open(QFile::ReadOnly);
    if(!res)
    {
        g_showMessageBox(this, QMessageBox::Information, tr("Can't open file"), path, QMessageBox::Close);
        return;
    }

    QTextStream in(&file);
    QString line;

    do
    {
        line = in.readLine();

        if( (line == "") || (line.at(0) == ';'))
        {
            continue;
        }else
        {
            QList <QString> list;
            list = line.split(',');
            if(list.length() == 7)
            {
                ui->cableComboBox->addItem(list.at(0));
                m_cablesList.append(line);
            }else
            {
                qDebug() << "Settings::openCablesFile: Error: Len != 7";
            }
        }
    } while (!line.isNull());
}


void Settings::on_cableComboBox_currentIndexChanged(int index)
{
    if(index > 0)
    {
        QString str = m_cablesList.at(index-1);
        QList <QString> paramsList = str.split(',');
        //1. Cable name
        ui->cableR0->setText( paramsList.at(1));//2. R0 in Ohm
        ui->velocityFactor->setText(paramsList.at(2));//3. Velocity factor
        ui->conductiveLoss->setText(paramsList.at(3));//4. Conductive loss
        ui->dielectricLoss->setText(paramsList.at(4));//5. Dielectric loss
        ui->cableLossComboBox->setCurrentIndex(paramsList.at(5).toInt());//6. Loss units (0=dB/100ft, 1=dB/ft, 2=dB/100m, 3=dB/m)
        bool anyFq = (bool)paramsList.at(6).toInt();//7. Frequency in MHz at which loss is specified (or 0 for any frequency)
        if(!anyFq)
        {
            ui->anyFq->setChecked(true);
        }else
        {
            ui->atFq->setChecked(true);
        }
    }
}

void Settings::on_updateGraphsBtn_clicked()
{
    emit paramsChanged();
}

QString Settings::setIniFile()
{
    return localDataPath("AntScope2.ini");
}

//20260930_vn : до 221a00f файл налаштувань називався antscope2.ini, а
// calibration.cpp читав AntScope2.ini. Розбіжність усунули на користь
// AntScope2.ini — але на чутливих до регістру файлових системах (Linux, macOS)
// це два різні файли, тож без переносу оновлення мовчки втрачає налаштування,
// посилання на калібрування та реєстраційні дані (група Mainwindow: userName,
// eMail). На Windows регістр не має значення: QFile::exists(newPath) знайде
// той самий файл, умова не спрацює, перейменування не відбудеться.
void Settings::migrateLegacyIniFile()
{
    const QString newPath = localDataPath("AntScope2.ini");
    const QString oldPath = localDataPath("antscope2.ini");

    if (oldPath == newPath)
        return;                       // шлях не залежить від регістру
    if (QFile::exists(newPath))
        return;                       // уже є актуальний файл — нічого не чіпаємо
    if (!QFile::exists(oldPath))
        return;                       // нема що переносити

    if (QFile::rename(oldPath, newPath))
        qInfo() << "Migrated settings file:" << oldPath << "->" << newPath;
    else
        qWarning() << "Failed to migrate settings file from" << oldPath
                   << "to" << newPath << "- settings will be recreated";
}

QString Settings::localDataPath(QString _fileName)
{
// Mac OS X and iOS
#ifdef Q_OS_DARWIN
    QDir dir_ini3 = QStandardPaths::writableLocation(QStandardPaths::HomeLocation);
    return dir_ini3.absoluteFilePath("RigExpert/AntScope2/" + _fileName);
#endif

// Linux
#ifdef Q_OS_LINUX
    extern bool g_raspbian;
    if (g_raspbian)
    {
        return "/usr/share/RigExpert/AntScope2/" + _fileName;
    }
    QDir dir = localDataFolder();
    return dir.absoluteFilePath(_fileName);
#endif

// Windows
#ifdef Q_OS_WIN
    // QDir dir_ini1 = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    // return dir_ini1.absoluteFilePath("RigExpert/AntScope2/" + _fileName);
    QDir dir_ini1 = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    // return dir_ini1.absoluteFilePath("RigExpert/AntScope2/" + _fileName);
    return dir_ini1.absoluteFilePath(_fileName);

#endif
  qDebug("TODO Settings::localDataPath");
  return QString();
}

QString Settings::localDataFolder()
{
// Mac OS X and iOS
#ifdef Q_OS_DARWIN
    return QStandardPaths::writableLocation(QStandardPaths::HomeLocation);
#endif
// Linux
#ifdef Q_OS_LINUX
    extern bool g_raspbian;
    if (g_raspbian)
    {
        return "/usr/share/RigExpert/AntScope2/";
    }
    QDir dir = QCoreApplication::applicationDirPath() + "/..";
    return dir.canonicalPath();
#endif
// Windows
#ifdef Q_OS_WIN
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
#endif
  qDebug("TODO Settings::localDataPath");
  return QString();
}

QString Settings::languageDataFolder()
{
#ifdef Q_OS_LINUX
    extern bool g_raspbian;
    if (g_raspbian)
    {
        return "/usr/share/RigExpert/AntScope2";
    }
    return localDataFolder();
#endif
    return QCoreApplication::applicationDirPath();
}

QString Settings::programDataPath(QString _fileName)
{
// Mac OS X and iOS
#ifdef Q_OS_DARWIN
    QDir dir0 = QCoreApplication::applicationDirPath();
    return dir0.absoluteFilePath("Resources/" + _fileName);
#endif

// Linux
#ifdef Q_OS_LINUX
    return localDataPath(_fileName);
#endif

    QString configDataDirString = QStandardPaths::standardLocations(QStandardPaths::AppConfigLocation).at(1);
    QDir dir1(configDataDirString); // "C:/ProgramData/<APPNAME>"
    dir1.cdUp(); // cd ..
    return dir1.absoluteFilePath("RigExpert/AntScope2/" + _fileName);
}

void Settings::on_aa30bootFound()
{
    ui->serialLabel->setText(m_analyzer->getSerialNumber());
    ui->analyzerModelLabel->setText(m_analyzer->getModelString());
    QString version = QString::number(m_analyzer->getVersion());
    ui->versionLabel->setText(version);
    ui->checkUpdatesBtn->setEnabled(true);
}

void Settings::on_aa30updateComplete()
{
    this->close();
}
 //vnn_01 do what you need here
void  Settings::closeEvent(QCloseEvent *event)
{
    //if close by [X] btn
    if(vnn_FormOn ){
         MainWindow::m_mainWindow->closeSettingsDialog();
    }
    // then call parent's procedure
   // QWidget::closeEvent(event);
}


void Settings::on_autoUpdatesCheckBox(bool checked)
{
    emit firmwareAutoUpdateStateChanged(checked);
}

void Settings::on_checkBox_AntScopeAutoUpdate_clicked(bool checked)
{
    emit antScopeAutoUpdateStateChanged(checked);
}

void Settings::setFirmwareAutoUpdate(bool checked)
{
    ui->autoUpdatesCheckBox->setChecked(checked);
}

void Settings::setAntScopeAutoUpdate(bool checked)
{
    ui->checkBox_AntScopeAutoUpdate->setChecked(checked);
}

void Settings::setAntScopeVersion(QString version)
{
    ui->antScopeVersion->setText(version);
}

void Settings::setLanguages(QStringList list, int number)
{
    ui->languageComboBox->addItems(list);
    ui->languageComboBox->setCurrentIndex(number);
}

void Settings::on_translate()
{
    ui->retranslateUi(this);
    ui->cableComboBox->setItemText(0, tr("Change parameters or choose from list..."));
}

void Settings::on_languageComboBox_currentIndexChanged(int index)
{
    emit languageChanged(index);
}

void Settings::on_closeButton_clicked()
{
    accept();
}

void Settings::onBandsComboBox_currentIndexChanged(int index)
{
    QString band = ui->bandsCombobox->itemText(index);

    m_settings->beginGroup("Settings");
    m_settings->setValue("current_band", band);
    m_settings->endGroup();

    emit bandChanged(band);
}

void Settings::setBands(QList<QString> list)
{
    foreach (QString band, list) {
        ui->bandsCombobox->addItem(band);
    }

    m_settings->beginGroup("Settings");
    QString current_band = m_settings->value("current_band", "").toString();
    m_settings->endGroup();
    connect(ui->bandsCombobox, SIGNAL(currentIndexChanged(int)), this, SLOT(onBandsComboBox_currentIndexChanged(int)));
    ui->bandsCombobox->setCurrentText(current_band);
}

void Settings::initCustomizeTab()
{
    ui->comboBoxName->blockSignals(true);
    ui->comboBoxPrototype->blockSignals(true);

    ui->comboBoxPrototype->hide();
    ui->label_19->hide();

    ui->comboBoxPrototype->clear();
    ui->comboBoxName->clear();


    //CustomAnalyzer::load(m_settings);
    QString curAlias = CustomAnalyzer::currentAlias();
#ifdef NEW_ANALYZER
    //QList<AnalyzerParameters*> analyzers = AnalyzerParameters::analyzers();
    foreach (AnalyzerParameters* param, AnalyzerParameters::analyzers()) {
        ui->comboBoxPrototype->addItem(param->name());
    }
#else
    for (int idx=0; idx<QUANTITY; idx++) {
        ui->comboBoxPrototype->addItem(names[idx]);
    }
#endif
    const QMap<QString, CustomAnalyzer>& map = CustomAnalyzer::getMap();
    QStringList keys = map.keys();
    for (int idx=0; idx<keys.size(); idx++) {
        ui->comboBoxName->addItem(map[keys[idx]].alias());
    }

    CustomAnalyzer::setCurrent(curAlias);
    CustomAnalyzer* ca = CustomAnalyzer::getCurrent();
    if (ca != nullptr) {
        ui->comboBoxName->setCurrentText(ca->alias());
        ui->lineEditMin->setText(ca->minFq());
        ui->lineEditMax->setText(ca->maxFq());
        ui->spinBoxWidth->setValue(ca->width());
        ui->spinBoxHeight->setValue(ca->height());
        ui->comboBoxPrototype->setCurrentText(ca->prototype());
    } else {
        on_comboBoxName_currentIndexChanged(ui->comboBoxName->currentIndex());
    }

    connect(ui->customizeCheckBox, &QCheckBox::toggled, this, &Settings::on_enableCustomizeControls);
    connect(ui->btnAdd, &QPushButton::clicked, this, &Settings::on_addButton);
    connect(ui->btnRemove, &QPushButton::clicked, this, &Settings::on_removeButton);
    connect(ui->btnAply, &QPushButton::clicked, this, &Settings::onApplyButton);
    connect(ui->comboBoxPrototype, SIGNAL(currentIndexChanged(int)), this, SLOT(on_comboBoxPrototype_currentIndexChanged(int)));
    connect(ui->comboBoxName, SIGNAL(currentIndexChanged(int)), this, SLOT(on_comboBoxName_currentIndexChanged(int)));
    ui->customizeCheckBox->setChecked(CustomAnalyzer::customized());

    ui->comboBoxName->blockSignals(false);
    ui->comboBoxPrototype->blockSignals(false);
    on_enableCustomizeControls(CustomAnalyzer::customized());

    // auto calibration
    m_settings->beginGroup("Auto-calibration");
    ui->lineEditMinLength->setText(QString::number(m_settings->value("cable_length_min", 0).toDouble()));
    ui->lineEditMaxLength->setText(QString::number(m_settings->value("cable_length_max", 0.02).toDouble()));
    ui->lineEditStepLength->setText(QString::number(m_settings->value("cable_length_steps", 100).toDouble()));
    ui->lineEditMinR->setText(QString::number(m_settings->value("cable_res_min", 20).toDouble()));
    ui->lineEditMaxR->setText(QString::number(m_settings->value("cable_res_max", 40).toDouble()));
    ui->lineEditStepR->setText(QString::number(m_settings->value("cable_res_steps", 100).toDouble()));
    m_settings->endGroup();
}

void Settings::on_enableCustomizeControls(bool enable)
{
    ui->comboBoxName->setEnabled(enable);
    ui->comboBoxPrototype->setEnabled(enable);
    ui->lineEditMin->setEnabled(enable);
    ui->lineEditMax->setEnabled(enable);
    ui->spinBoxWidth->setEnabled(enable);
    ui->spinBoxHeight->setEnabled(enable);
    ui->btnAdd->setEnabled(enable);
    ui->btnRemove->setEnabled(enable);
    CustomAnalyzer::customize(enable);
}

void Settings::on_comboBoxPrototype_currentIndexChanged(int index)
{
    if (index < 0)
        return;
#ifdef NEW_ANALYZER
    AnalyzerParameters* param = AnalyzerParameters::byIndex(index);
    if (param == nullptr)
        return;
    ui->lineEditMin->setText(param->minFq());
    ui->lineEditMax->setText(param->maxFq());
    ui->spinBoxWidth->setValue(param->width());
    ui->spinBoxHeight->setValue(param->height());
#else
    ui->lineEditMin->setText(minFq[index]);
    ui->lineEditMax->setText(maxFq[index]);
    ui->spinBoxWidth->setValue(lcdWidth[index]);
    ui->spinBoxHeight->setValue(lcdHeight[index]);
#endif
}

void Settings::on_comboBoxName_currentIndexChanged(int index)
{
    Q_UNUSED(index)
    QString key = ui->comboBoxName->currentText();
    if (!key.isEmpty()) {
        CustomAnalyzer::setCurrent(key);
        CustomAnalyzer* ca = CustomAnalyzer::get(key);
        if (ca != nullptr) {
            ui->comboBoxName->setCurrentText(ca->alias());
            ui->lineEditMin->setText(ca->minFq());
            ui->lineEditMax->setText(ca->maxFq());
            ui->spinBoxWidth->setValue(ca->width());
            ui->spinBoxHeight->setValue(ca->height());
            ui->comboBoxPrototype->setCurrentText(ca->prototype());
        }
    }
}

void Settings::onApplyButton()
{
    if (ui->comboBoxName->currentText().isEmpty())
        return;
    CustomAnalyzer ca;
    ca.setAlias(ui->comboBoxName->currentText());
    ca.setPrototype(ui->comboBoxPrototype->currentText());
    ca.setMinFq(ui->lineEditMin->text());
    ca.setMaxFq(ui->lineEditMax->text());
    ca.setWidth(ui->spinBoxWidth->value());
    ca.setHeight(ui->spinBoxHeight->value());
    CustomAnalyzer::add(ca);
    CustomAnalyzer::setCurrent(ca.alias());
    CustomAnalyzer::save();

    // auto calibration
    m_settings->beginGroup("Auto-calibration");
    m_settings->setValue("cable_length_min", ui->lineEditMinLength->text().toDouble());
    m_settings->setValue("cable_length_max", ui->lineEditMaxLength->text().toDouble());
    m_settings->setValue("cable_length_steps", ui->lineEditStepLength->text().toDouble());
    m_settings->setValue("cable_res_min", ui->lineEditMinR->text().toDouble());
    m_settings->setValue("cable_res_max", ui->lineEditMaxR->text().toDouble());
    m_settings->setValue("cable_res_steps", ui->lineEditStepR->text().toDouble());
    m_settings->endGroup();

    initCustomizeTab();
}

void Settings::on_removeButton()
{
    if (ui->comboBoxName->currentText().isEmpty())
        return;
    CustomAnalyzer::remove(ui->comboBoxName->currentText());
    CustomAnalyzer::save();
    initCustomizeTab();
}

void Settings::on_addButton()
{
    ui->comboBoxName->setCurrentText("");
    ui->comboBoxPrototype->setCurrentText("names[0]");
    ui->lineEditMin->setText("0");
    ui->lineEditMax->setText("0");
    ui->spinBoxWidth->setValue(0);
    ui->spinBoxHeight->setValue(0);
}

void Settings::on_fqMinFinished()
{
    QString str = ui->lineEditMin->text();
    str.remove(' ');
    ui->lineEditMin->setText(appendSpaces(str));
}

void Settings::on_fqMaxFinished()
{
    QString str = ui->lineEditMax->text();
    str.remove(' ');
    ui->lineEditMax->setText(appendSpaces(str));
}

void Settings::on_PointsFinished()
{
    QString str = ui->lineEditPoints->text();
    m_calibration->setDotsNumber(str.toInt());
}

void Settings::on_systemImpedance()
{
    qDebug() << "Settings::on_systemImpedance";
    double Z0 = ui->lineEdit_systemImpedance->text().toDouble();
    if((Z0 > 0) && (Z0 <= 1000))
    {
        emit Z0Changed(Z0);
    }
}

void Settings::on_exportCableSettings()
{
    QString desc;
    if (m_farEndMeasurement != 0) {
        QString units="dB/100ft";
        int index = ui->cableLossComboBox->currentIndex();//(paramsList.at(5).toInt());//6. Loss units (0=dB/100ft, 1=dB/ft, 2=dB/100m, 3=dB/m)
        switch(index) {
            case 1: units="dB/ft"; break;
            case 2: units="dB/100m"; break;
            case 3: units="dB/m"; break;
        }
        QString fq = ui->anyFq->isChecked() ? "any frequency" : (ui->atMHz->text() + " MHz");

        desc += QString("! %1 cable:\n")
                .arg(m_farEndMeasurement==1?"Subtract":"Add");
        desc += QString("! Velocity factor %1\n")
                .arg(ui->velocityFactor->text().toDouble(), 0, 'f', 6, QChar(' '));
        desc += QString("! Length %1, R0 %2\n")
                .arg(ui->cableLen->text().toDouble(), 0, 'f', 6, QChar(' '))
                .arg(ui->cableR0->text().toDouble(), 0, 'f', 2, QChar(' '));
        desc += QString("! Conductive loss %1 %2 at %3\n")
                .arg(ui->conductiveLoss->text().toDouble(), 0, 'f', 6, QChar(' '))
                .arg(units)
                .arg(fq);
        desc += QString("! Dielectric loss %1 %2 at %3")
                .arg(ui->dielectricLoss->text().toDouble(), 0, 'f', 6, QChar(' '))
                .arg(units)
                .arg(fq);
    } else {
        desc = "! Ignore cable";
    }
    emit exportCableSettings(desc);
}

void Settings::setConnectButtonText(bool _connect)
{
    m_connectedButton = _connect;
    //ReDeviceInfo::InterfaceType type = m_analyzer->connectionType();
    if (_connect)
        ui->connectSerialBtn->setText(tr("Connect analyser"));
    else
        ui->connectSerialBtn->setText(tr("Disconnect analyser"));
    ui->connectSerialBtn->update();
}

#if 0
void Settings::showColorDialog()
{
    m_settings->beginGroup("Settings");
    QString strColor = m_settings->value("chart-background", "#ffffff").toString();
    QColor color;
    color.setNamedColor(strColor);
    color = QColorDialog::getColor(color, this );
    if (color.isValid()) {
        strColor = color.name();
        m_settings->setValue("chart-background", strColor);
        ui->bkgButton->setStyleSheet("QToolButton{background-color: " + strColor + ";}");
        emit chartBackgroundChanged(color);
    }
    m_settings->endGroup();
}
#endif
void Settings::showColorDialog()
{
    m_settings->beginGroup("Settings");
    QString strColor = m_settings->value("chart-background", "#ffffff").toString();
    QColor color;
//    color.fromString(strColor);
    color.setNamedColor(strColor);
    QColorDialog dlg;
    dlg.setOption(QColorDialog::DontUseNativeDialog, true);
    QString style = R"(
        QColorDialog {
            background-color: #2b2b2b;
        }

        QColorDialog QLabel {
            color: white;
        }

        QColorDialog QLineEdit,
        QColorDialog QSpinBox {
            background-color: #3c3c3c;
            color: white;
            border: 1px solid #555;
        }

        QColorDialog QPushButton {
            background-color: #444;
            color: white;
            border: 1px solid #666;
            padding: 5px;
        }

        QColorDialog QPushButton:hover {
            background-color: #555;
        }
        )";
    dlg.setStyleSheet(style);
    if (dlg.exec() == QDialog::Accepted) {
        color = dlg.currentColor();
        if (color.isValid()) {
            strColor = color.name();
            m_settings->setValue("chart-background", strColor);
            ui->bkgButton->setStyleSheet("QToolButton{background-color: " + strColor + ";}");
            emit chartBackgroundChanged(color);
        }
    }
    m_settings->endGroup();
}


void Settings::setRestrictFq(bool value)
{
    m_restrictFq = value;
    ui->fqRestrictCheckBox->setChecked(!m_restrictFq);
}

bool Settings::getRestrictFq()
{
    return m_restrictFq;
}

void Settings::on_registerApplication(QString user, QString mail)
{
    //20260930_vn : другий рубіж — слот викликається і напряму, не лише з кнопки
    if (tlsUnavailableNotice(this))
        return;
    // notice and consent (text A) and the data in one dialog: nothing is sent without Send
    // with the consent box ticked (task "Next AntScope2 release for Windows", section 2)
    PrivacyConsentDialog dlg(PrivacyConsentDialog::AppRegistration, this);
    dlg.addField(QStringLiteral("name"), tr("User name"), user, true, false);
    dlg.addField(QStringLiteral("email"), tr("E-mail"), mail, true, true, true);
    if (dlg.exec() != QDialog::Accepted)
        return;
    m_licenseAgent.registerApllication(dlg.value(QStringLiteral("name")), dlg.value(QStringLiteral("email")));
}

void Settings::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    qreal ht = height();
    QRadialGradient gradient(width()/2, ht-ht/4, width()/2);

    gradient.setColorAt(0.7, QColor("#020202"));
    gradient.setColorAt(0.3, QColor("#138fc3"));

    painter.fillRect(rect(), gradient);
}
