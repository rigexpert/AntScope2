#include "hid_analyzer.h"
#include "customanalyzer.h"
#include <QtConcurrent/QtConcurrentRun>
#include <QThread>
#include <QElapsedTimer>
#include <QRegularExpression>
#include "analyzerpro.h"

extern bool g_usbOnly;
extern int g_showMessageBox(QWidget* parent, QMessageBox::Icon icon,
                            QString title, QString text,
                            QMessageBox::StandardButtons buttons = QMessageBox::Ok,
                            QMessageBox::StandardButton defaultButton = QMessageBox::NoButton);

HidAnalyzer::HidAnalyzer(QObject *parent) : BaseAnalyzer(parent),
      m_chartTimer(nullptr),
      m_analyzerPresent(false),
      m_bootMode(false),
      m_devices(nullptr),
      m_futureRefresh(nullptr),
      m_watcherRefresh(nullptr)
{
    m_type = ReDeviceInfo::HID;
    m_hidDevice = nullptr;
    m_checkTimer = new QTimer(this);
    //QObject::connect(m_checkTimer, SIGNAL(timeout()), this, SLOT(checkTimerTick()));
    connect(m_checkTimer, &QTimer::timeout, this, &HidAnalyzer::checkTimerTick);
    m_checkTimer->start(1000);

    m_chartTimer = new QTimer(this);
    QObject::connect(m_chartTimer, SIGNAL(timeout()), this, SLOT(timeoutChart()));
    m_chartTimer->start(5);

    //m_sendTimer = new QTimer(this);
    //QObject::connect(m_sendTimer, SIGNAL(timeout()), this, SLOT(continueMeasurement()));

    m_hidReadTimer = new QTimer(this);
    QObject::connect(m_hidReadTimer, SIGNAL(timeout()), this, SLOT(hidRead()));
    m_hidReadTimer->start(1);

    QTimer::singleShot(1000, this, &HidAnalyzer::startResresh);
}

void HidAnalyzer::startResresh()
{
    return;
    qDebug() << "HidAnalyzer::startResresh()";
    if (m_futureRefresh == nullptr) {
        m_futureRefresh = new QFuture<struct hid_device_info*>;
        m_watcherRefresh = new QFutureWatcher<struct hid_device_info*>;
        QObject::connect(m_watcherRefresh, SIGNAL(finished()), this, SLOT(refreshReady()));
    }

    *m_futureRefresh = QtConcurrent::run(&HidAnalyzer::refreshThreadStarted, this);
    m_watcherRefresh->setFuture(*m_futureRefresh);
}

HidAnalyzer::~HidAnalyzer()
{
    if (m_devices != nullptr) {
        hid_free_enumeration(m_devices);
        m_devices = nullptr;
    }
    delete m_futureRefresh;
    m_futureRefresh = nullptr;
    delete m_watcherRefresh;
    m_watcherRefresh = nullptr;

    if(m_checkTimer != nullptr)
    {
        m_checkTimer->stop();
        delete m_checkTimer;
        m_checkTimer = nullptr;
    }
    if(m_chartTimer != nullptr)
    {
        m_chartTimer->stop();
        delete m_chartTimer;
        m_chartTimer = nullptr;
    }
    if(m_sendTimer != nullptr)
    {
        m_sendTimer->stop();
        delete m_sendTimer;
        m_sendTimer = nullptr;
    }
    if(m_hidReadTimer != nullptr)
    {
        m_hidReadTimer->stop();
        delete m_hidReadTimer;
        m_hidReadTimer = nullptr;
    }
    disconnectHid();
}

void HidAnalyzer::nonblocking (int nonblock)
{
    hid_set_nonblocking(m_hidDevice, nonblock);
}


bool HidAnalyzer::searchAnalyzer(bool arrival)
{
    if (! g_usbOnly)
        return false;

    qDebug() << "HidAnalyzer::searchAnalyzer";
    bool result = false;
    if(arrival)//add device
    {
        struct hid_device_info *devs=nullptr, *cur_dev=nullptr;
        QMutexLocker locker(&m_mutexSearch);
        devs = m_devices;
        if (devs == nullptr)
            return false;

        AnalyzerParameters* analyzer = AnalyzerParameters::byIndex(SelectionParameters::selected.modelIndex);
        if (analyzer == nullptr)
            return false;

        cur_dev = pickDevice(devs, analyzer->prefix());
        if (cur_dev != nullptr) {
            m_serialNumber = QString::fromWCharArray(cur_dev->serial_number);
            result = connectHid(RE_VID, RE_PID);
            if (result) {
                emit analyzerFound(analyzer->index());
                return true;
            }
        }
        return false;
    } else {
        struct hid_device_info *devs, *cur_dev;
        if (!m_mutexSearch.tryLock())
            return false;

        devs = m_devices;
        if (devs == nullptr) {
            m_mutexSearch.unlock();
            return false;
        }

        cur_dev = devs;
        while (cur_dev != nullptr) {
            if (QString::fromWCharArray(cur_dev->serial_number) == m_serialNumber) {
                if (cur_dev->vendor_id == RE_VID && cur_dev->product_id == RE_PID ||
                    cur_dev->vendor_id == RE_BOOT_VID && cur_dev->product_id == RE_BOOT_PID ) {
                    m_mutexSearch.unlock();
                    return false;
                }
            }
            cur_dev = cur_dev->next;
        }
        m_mutexSearch.unlock();

        m_bootMode = false;
        m_analyzerModel = 0;
        emit analyzerDisconnected();
        disconnectHid();
    }
    return false;
}

bool HidAnalyzer::connectHid(quint32 vid, quint32 pid)
{
    if(m_hidDevice != nullptr)
    {
        return false;
    }

    wchar_t* serial = new wchar_t[m_serialNumber.length()+1];
    m_serialNumber.toWCharArray(serial);
    serial[m_serialNumber.length()] = 0;
    m_hidDevice = hid_open(vid, pid, serial);//m_hidDevice = hid_open(RE_VID, RE_PID, serial);

    if(m_hidDevice != nullptr)
    {
        hid_set_nonblocking(m_hidDevice, 1);
        m_parseState = WAIT_VER;
        sendData("VER\r\n");
        sendData("FULLINFO\r\n");
        return true;
    }
    else
    {
        return false;
    }
}

bool HidAnalyzer::disconnectHid(void)
{
    if(m_hidDevice != nullptr)
    {
        hid_close(m_hidDevice);
        m_hidDevice = nullptr;
        return true;
    }
    else
    {
        return false;
    }
}

void HidAnalyzer::checkTimerTick ()
{
    // TODO
    if (g_usbOnly)
        searchAnalyzer(m_analyzerModel != 0);
    // TODO
}

qint64 HidAnalyzer::sendCommand(const QString& data)
{
    if(m_hidDevice == nullptr)
    {
        return 0;
    }
    //qDebug() << "HidAnalyzer::sendCommand: " << data;
    unsigned char buf[REPORT_SIZE] = {0};
    int size = data.length();
    if(size != 0)
    {
        buf[0] = ANTSCOPE_REPORT;
        buf[1] = (unsigned char)size;
        for (int i = 0; i < size; i++)
        {
            buf[i+2] = data[i].toLatin1();
        }
        return hid_write(m_hidDevice, buf, REPORT_SIZE);
    }
    return 0;
}

qint64 HidAnalyzer::sendData(const QByteArray& data)
{
    if(m_hidDevice == nullptr)
    {
        return 0;
    }
    //qDebug() << "HidAnalyzer::sendData: " << data;
    unsigned char buf[REPORT_SIZE+1] = {0};
    int size = data.length();
    if(size != 0)
    {
        buf[0] = ANTSCOPE_REPORT;
        buf[1] = (unsigned char)size;
        for (int i = 0; i < size; i++)
        {
            buf[i+2] = data[i];
        }
        qint64 written = hid_write(m_hidDevice, buf, REPORT_SIZE);
        QByteArray arr((const char*)buf, REPORT_SIZE+1);
        qDebug() << "HidAnalyzer::sendData" << arr.toHex();
        return written;
    }
    return 0;
}

void HidAnalyzer::timeoutChart()
{
    quint32 len;
    QStringList stringList;
    QString str;

    if (!isMeasuring())
    {
        m_stringList.clear();
        return;
    }

    if (m_parseState == WAIT_USER_DATA)
    {
        timeoutChartUser();
        return;
    }

    if (m_parseState == WAIT_S21_DATA)
    {
        timeoutChartS21();
        return;
    }

    len = m_stringList.length();

    if(len >=1)
    {
        str = m_stringList.takeFirst();

        QString tempString;
        //qDebug() << str;
        for(qint32 i = 0; i < str.length(); ++i)
        {
            if(str.at(i) == ',')
            {
                stringList.append(tempString);
                tempString.clear();
            }else
            {
                tempString.append(str.at(i));
            }
            if(i == str.length()-1)
            {
                stringList.append(tempString);
                tempString.clear();
            }
        }
        while(stringList.length() >= 3)
        {
            bool ok;
            RawData data;

            str = stringList.takeFirst();
            data.fq = str.toDouble(&ok);
            if (!ok)
                qDebug() << "***** ERROR: " << str;
            str = stringList.takeFirst();
            data.r = str.toDouble(&ok);
            if (!ok ||  qIsNaN(data.r))
                qDebug() << "***** ERROR: " << str;

            str = stringList.takeFirst();
            data.x = str.toDouble(&ok);
            if (!ok ||  qIsNaN(data.x))
                qDebug() << "***** ERROR: " << str;

            emit newData(data);
        }
    }
}

void HidAnalyzer::timeoutChartS21()
{
    quint32 len;
    QStringList stringList;
    QString str;

    if (!isMeasuring())
    {
        m_stringList.clear();
        return;
    }

    len = m_stringList.length();

    if(len >=1)
    {
        str = m_stringList.takeFirst();

        QString tempString;
        for(qint32 i = 0; i < str.length(); ++i)
        {
            if(str.at(i) == ',')
            {
                stringList.append(tempString);
                tempString.clear();
            }else
            {
                tempString.append(str.at(i));
            }
            if(i == str.length()-1)
            {
                stringList.append(tempString);
                tempString.clear();
            }
        }
        while(stringList.length() >= 3)
        {
            bool ok;
            S21Data data;

            str = stringList.takeFirst();
            data.fq = str.toDouble(&ok);
            if (!ok)
                qDebug() << "***** ERROR: " << str;
            str = stringList.takeFirst();
            data.s21 = str.toDouble(&ok);
            if (!ok ||  qIsNaN(data.s21))
                qDebug() << "***** ERROR: " << str;

            str = stringList.takeFirst();
            data.stage = str.toInt(&ok);
            if (!ok ||  qIsNaN(data.stage))
                qDebug() << "***** ERROR: " << str;

            emit newS21Data(data);
        }
    }
}

void HidAnalyzer::timeoutChartUser()
{
    quint32 len = m_stringList.length();
    if(len >=1)
    {
        QString str = m_stringList.takeFirst();

        bool isHeader = str[0] == '#';
        str.replace('#', ' ');
        QStringList fields = str.split(',');

        if (isHeader) {
            emit newUserDataHeader(fields);
            return;
        }

        RawData rdata;
        UserData udata;
        bool ok;
        QString field = fields.takeFirst();
        rdata.fq = field.toDouble(&ok);
        if (!ok) {
            qDebug() << "***** ERROR: " << str;
            return;
        }
        udata.fq = rdata.fq;
        field = fields.takeFirst();
        rdata.r = field.toDouble(&ok);
        if (!ok) {
            qDebug() << "***** ERROR: " << str;
            return;
        }
        field = fields.takeFirst();
        rdata.x = field.toDouble(&ok);
        if (!ok) {
            qDebug() << "***** ERROR: " << str;
            return;
        }
        while (!fields.isEmpty()) {
            udata.values.append(fields.takeFirst().toDouble(&ok));
            if (!ok) {
                qDebug() << "***** ERROR: " << str;
                return;
            }
        }
        emit newUserData(rdata, udata);
    }
}


void HidAnalyzer::hidRead (void)
{
    if(m_hidDevice == nullptr)
    {
        return;
    }
    //20260929_vn : readBuff ініціалізовано (коментар 20260928_vn перезбережено в UTF-8), щоб короткий звіт не давав сміття
    unsigned char readBuff[REPORT_SIZE] = {0};
    int read = hid_read(m_hidDevice, readBuff, sizeof(readBuff));
    int lenMax = 0;
    m_mutexRead.lock();
    //20260929_vn : мінімальний кадр — [0] тип звіту + [1] довжина
    if(read > 2)
    {
        if(readBuff[0] == ANTSCOPE_REPORT)
        {
            lenMax = readBuff[1];
            //20260929_vn : довжину задає пристрій, тож обмежуємо її не лише
            // розміром буфера, а й фактично прочитаним обсягом — інакше в
            // m_incomingBuffer потрапляють байти, яких пристрій не надсилав.
            const int maxPayload = qMin(read, static_cast<int>(sizeof(readBuff))) - 2;
            if(lenMax > maxPayload){lenMax = maxPayload;}
            for(int i = 0; i < lenMax; i++)
            {
                m_incomingBuffer.append(readBuff[i+2]);
            }

            int ret = parse(m_incomingBuffer);
            m_incomingBuffer.remove(0,ret);
        }
    }
    m_mutexRead.unlock();
}

qint32 HidAnalyzer::parse (QByteArray arr)
{
    quint32 retVal = 0;
    if (getParseState() == WAIT_MATCH_PROFILE_B16) {
        emit receivedMatch_ProfileB16(arr);
        return arr.size();
    } else if (getParseState() == WAIT_MATCH_12) {
        emit receivedMatch_12(arr);
        return arr.size();
    } else if (getParseState() == WAIT_CALFIVEKOHM_START)
    {
        setParseState(WAIT_CALFIVEKOHM);
        AnalyzerPro* analyzer = qobject_cast<AnalyzerPro*>(parent());
        int pos = arr.indexOf("\r\n");
        QString result = arr.left(pos);
        int num = result.toInt();
        result = " START";
        emit analyzer->updateAutocalibrate5(num, result);
        return (result.length()+2);
    } else if (getParseState() == WAIT_CALFIVEKOHM)
    {
        AnalyzerPro* analyzer = qobject_cast<AnalyzerPro*>(parent());
        int pos = arr.indexOf("\r\n");
        QString result = arr.left(pos);
        if (result.contains("OK") || result.contains("ERROR")) {
            setParseState(WAIT_NO);
            emit analyzer->stopAutocalibrate5();
        } else {
            int num = result.toInt();
            AnalyzerPro* analyzer = qobject_cast<AnalyzerPro*>(parent());
            emit analyzer->updateAutocalibrate5(num, result);
        }
        return (result.length()+2);

    } else if(m_parseState == WAIT_SCREENSHOT_DATA)
    {
        int pos = arr.indexOf("screencomp: ");
        if(pos == 0)
        {
            return 12;
        }else
        {
            emit analyzerScreenshotDataArrived(arr);
            retVal += arr.length();
            return retVal;
        }
    }else if(m_parseState == WAIT_ANALYZER_UPDATE)
    {
        //
    }else if(arr.length() >= 1)
    {
        QStringList stringList;
        QString tempString;
        for(qint32 i = 0; i < arr.length(); ++i)
        {
            if(arr.at(i) == '\n')
            {
                retVal++;
                stringList.append(tempString);
                tempString.clear();
            }else
            {
                tempString.append(arr.at(i));
            }
        }
        if(stringList.isEmpty())
        {
            return 0;
        }

        //qDebug() << "-----------------------";
        //qDebug() << stringList;

        for(int i = 0; i < stringList.length(); ++i)
        {
            QString str = stringList.at(i);
            retVal += str.length();
            str.replace("\r", "");
            if(str.isEmpty())
            {
                continue;
            }
            if(str == "OK")
            {
                m_ok = true;
                continue;
            }
            if(str == "ERROR")
            {
//                if (m_parseState == WAIT_DATA)
//                    emit signalMeasurementError();
                qDebug() << "hid::parse ERROR";
                continue;
            }
            if(m_parseState == WAIT_VER)
            {
                if (str.indexOf("MAC\t") == 0) {
                    emit signalFullInfo(str);
                    continue;
                } else if (str.indexOf("SN\t") == 0) {
                    emit signalFullInfo(str);
                    continue;
                } else if (str.contains("NAME")) {
                    // skip FULLINFO field `NAME` to keep version obtained in VER
                    continue;
                } else if (str.contains("LIC")) {
                    // 20261210_it : Match answers VER with "<S/N>,<version>,LIC<n>" (FW 2.0:
                    // "181098765,2.0.0a,LIC3"), without its name, so the version was never read. It is
                    // kept in the 3-digit form of the other analyzers: "2.0.0a" -> "200" (shown 2.00)
                    static const QRegularExpression matchVer(
                        QStringLiteral("^\\d{9},(\\d+)\\.(\\d+)(?:\\.(\\d+))?"));
                    const QRegularExpressionMatch mv = matchVer.match(str);
                    if (mv.hasMatch()) {
                        const QString digits = mv.captured(1) + mv.captured(2) + mv.captured(3);
                        m_version = digits.left(3).leftJustified(3, QLatin1Char('0'));
                    }
                    qInfo() << "===== signalFullInfo" << str;
                    emit signalFullInfo(str);
                    continue;
                }

                AnalyzerParameters* param = AnalyzerParameters::current();
                if (param != nullptr) {
                    QString analyzer = param->name();
                    // case sensitive on purpose: Match FW 2.0 sends "HW\tREU.MATCH.MB.2.1" in FULLINFO,
                    // and a case-insensitive match took ".MA" from it as the version (2.0.8-test1)
                    int namePos = str.indexOf(analyzer);
                    if(namePos >= 0 )
                    {
                        int pos = analyzer.length() + 1;
                        if(str.length() >= pos+3)
                        {
                            m_version.clear();
                            m_version.append(str.at(pos));
                            m_version.append(str.at(pos+1));
                            m_version.append(str.at(pos+2));
                        }
                        pos = str.indexOf("REV ");
                        if(pos >= 0)
                        {
                            //qDebug() << "FULLINFO: " << str;
                            pos += 4;
                            int revLen = str.length() - pos;
                            m_revision.clear();
                            for(int t = 0; t < revLen; ++t)
                            {
                                m_revision.append(str.at(pos+t));
                            }
                        }else
                        {
                            m_revision.clear();
                            m_revision.append('1');
                        }
                        break;
                    }
                }
            }else if(m_parseState == WAIT_DATA || m_parseState == WAIT_USER_DATA || m_parseState == WAIT_S21_DATA)
            {
                m_stringList.append(str);
                str.clear();
                //qDebug() << "hid::parse" << m_stringList;
            }else if(m_parseState == WAIT_ANALYZER_DATA)
            {
                //qDebug() << str;
                emit analyzerDataStringArrived(str);
                str.clear();
            }
        }
        return retVal;
    }
    return 0;
}

void HidAnalyzer::makeScreenshot()
{
    m_parseState = WAIT_SCREENSHOT_DATA;
    nonblocking(true);
    m_incomingBuffer.clear();
    QString str = "screenshot\r";
    //qDebug() << "========== HidAnalyzer::makeScreenshot()";
    sendCommand(str);
    //QThread::currentThread()->msleep(100);
}

bool HidAnalyzer::waitAnswer()
{
    int times = 0;
    unsigned char buff[65];
    int ret;

    while (times < 1000)
    {
        QCoreApplication::processEvents();
        if(!m_hidDevice)
        {
            return false;
        }
        ret = hid_read_timeout(m_hidDevice, buff, 65, 60);
        if (ret == 0)
        {
            ++ times;

        } else if (ret > 0)
        {
            if (buff[0] == BL_CMD_OK)
            {
                return true;
            } else
            {
                return false;
            }
        }
    }
    return false;
}

void HidAnalyzer::preUpdate ()
{
    hid_close(m_hidDevice);
    m_hidDevice = nullptr;
    // Leaving boot mode (whichever way update() ended, success or
    // failure) - without this, a second update() call would skip the
    // boot-mode entry block above and immediately try to write firmware
    // commands to the now-null m_hidDevice.
    m_bootMode = false;
    searchAnalyzer(true);
}

bool HidAnalyzer::waitForBootDevice(qint64 timeoutMs)
{
    QElapsedTimer elapsed;
    elapsed.start();
    while (!elapsed.hasExpired(timeoutMs))
    {
        struct hid_device_info* devs = hid_enumerate(RE_BOOT_VID, RE_BOOT_PID);
        hid_device* newDevice = nullptr;
        for (struct hid_device_info* cur = devs; cur != nullptr; cur = cur->next)
        {
            // The serial number is preserved across the mode switch
            // (verified against a real capture). If for some reason it's
            // not known (m_serialNumber empty), fall back to matching on
            // VID:PID alone rather than refusing to proceed.
            QString serial = QString::fromWCharArray(cur->serial_number);
            if (!m_serialNumber.isEmpty() && serial != m_serialNumber)
            {
                continue;
            }
            newDevice = hid_open(RE_BOOT_VID, RE_BOOT_PID, cur->serial_number);
            if (newDevice != nullptr)
            {
                break;
            }
        }
        hid_free_enumeration(devs);

        if (newDevice != nullptr)
        {
            if (m_hidDevice != nullptr)
            {
                hid_close(m_hidDevice);
            }
            m_hidDevice = newDevice;
            hid_set_nonblocking(m_hidDevice, 1);
            m_bootMode = true;
            return true;
        }

        QCoreApplication::processEvents();
        QThread::msleep(100);
    }
    return false;
}

bool HidAnalyzer::update (QIODevice *fw)
{
    m_hidReadTimer->stop();
    if(!m_bootMode)
    {
        unsigned char buff[64] = {0};

        //Enter to BOOT mode-----------------------------
        memset(buff, 0, sizeof(buff));
        buff[0] = 1;
        memcpy(&buff[1], "RESET", strlen("RESET"));
        hid_write(m_hidDevice, buff, sizeof(buff));
        qDebug() << "RESET: " << hidError(m_hidDevice);

        // The device closes its normal-mode connection and re-enumerates
        // under RE_BOOT_VID:RE_BOOT_PID as its DFU bootloader, keeping the
        // same USB serial number (verified against a real capture of a
        // successful update - see docs/firmware-update-protocol-findings.md
        // in this tree). The app's normal hot-plug detection
        // (searchAnalyzer()/m_devices) is gated behind g_usbOnly and, even
        // if it were reachable, only ever looks for the application-mode
        // VID:PID - it can never find the device in this state. Poll for it
        // directly instead. 15s is a generous bound; the one real session
        // this was verified against re-enumerated within about 1.3s.
        if (!waitForBootDevice(15000))        {
            g_showMessageBox(nullptr, QMessageBox::Warning,tr("Warning"),tr("Can't enter to boot mode!"));
            return false;
        }
    }
    //Updating--------------------------------------
    unsigned char buff[65];
    bool firstWrite = true;
    QByteArray arr;
    int hret;
    bool res = true;
    int totsize = fw->bytesAvailable();

    if (totsize == 0) {
        return false;
    }

    for (int i = 0; i < totsize; i += 48)
    {
        memset(buff, 0, sizeof(buff));
        arr = fw->read(48);

        if (arr.length() <= 0) {
            break;
        }
        if (firstWrite) {
            buff[1] = BL_CMD_WRITE;
        } else {
            buff[1] = BL_CMD_DATA;
        }
        buff[2] = (unsigned char) arr.length();
        memcpy(&buff[3], arr.constData(), arr.length());
        hret = hid_write(m_hidDevice, buff, sizeof(buff));

        if (hret <= 0)
        {
            QString err = hidError(m_hidDevice);
            qDebug() << err;
            return false;
            break;
        }

        emit updatePercentChanged(i*100/totsize);
        QCoreApplication::processEvents();

        // Read and check the response to every chunk, not just the first.
        // hidapi's background read thread queues unread reports and drops
        // the oldest once the queue is full (see
        // docs/firmware-update-protocol-findings.md); previously only the
        // first chunk's response was ever consumed, so by the time the
        // final BL_CMD_CHECK was sent, the queue held nothing but stale
        // BL_CMD_OK reports left over from earlier chunks - the "checksum
        // verification" was reading one of those, not a real answer to
        // CHECK, and so reported success unconditionally. Reading (and
        // pacing on) every response fixes that as a side effect, and
        // means a real BL_CMD_ERROR from the device is no longer silently
        // ignored.
        firstWrite = false;
        res = waitAnswer();
        if (!res)        {
        //{ pull request #30
            // res = waitAnswer();
            // firstWrite = false;
            // if (!res)
            // {
            //     emit updatePercentChanged(100);
            //     return false;
            //     break;
            // }
            emit updatePercentChanged(100);
            return false;
        //}
        }
    }
    emit updatePercentChanged(100);
    if (res)
    {
        //check firmware
        memset(buff, 0, sizeof(buff));
        buff[1] = BL_CMD_CHECK;

        hret = hid_write(m_hidDevice, buff, sizeof(buff));
        if (hret > 0)
        {
            res = waitAnswer();
        } else
        {
            res = false;
        }

        if (res)
        {
            //start application
            memset(buff, 0, sizeof(buff));
            buff[1] = BL_CMD_START;
            hid_write(m_hidDevice, buff, sizeof(buff));
            g_showMessageBox(nullptr, QMessageBox::Information,tr("Finish"),tr("Successfully updated!"));
        }else
        {
            g_showMessageBox(nullptr, QMessageBox::Warning,tr("Warning"),tr("Update failed!"));
        }
    }
    preUpdate();
    m_hidReadTimer->start(1);
    return res;
}

/*
void HidAnalyzer::stopMeasure()
{
    sendData("off\r");
    m_isMeasuring = false;
}
*/
struct hid_device_info* HidAnalyzer::refreshThreadStarted()
{
    struct hid_device_info *devs = hid_enumerate(0x0, 0x0);
    return devs;
}

void HidAnalyzer::refreshReady()
{
    qDebug() << "HidAnalyzer::refreshReady()";
    QTimer::singleShot(1000, this, &HidAnalyzer::startResresh);

    struct hid_device_info* devs = m_futureRefresh->result();
    if (m_mutexSearch.tryLock()) {
        if (m_devices != nullptr) {
            hid_free_enumeration(m_devices);
        }
        m_devices = devs;
        m_mutexSearch.unlock();
    }
}

QString HidAnalyzer::hidError(hid_device* _device)
{
    const wchar_t* perr;
    perr = hid_error(_device);
    return QString::fromWCharArray(perr);
}

bool HidAnalyzer::connectAnalyzer()
{
    AnalyzerParameters* analyzer = AnalyzerParameters::byIndex(SelectionParameters::selected.modelIndex);
    if (analyzer == nullptr)
        return false;

    struct hid_device_info *devs = HidAnalyzer::refreshThreadStarted();
    if (devs == nullptr)
        return false;

    struct hid_device_info *cur_dev = pickDevice(devs, analyzer->prefix());
    if (cur_dev != nullptr) {
        m_serialNumber = QString::fromWCharArray(cur_dev->serial_number);
        bool result = connectHid(RE_VID, RE_PID);
        if (result) {
            emit analyzerFound(analyzer->index());
            return true;
        }
    }
    return false;
}

// 20261210_it : the analyzer chosen by the user (its serial number, saved as the selection id),
// and only when it is not there the first one of the same model. Before, the first device with
// the prefix was always taken: with two analyzers of one model on USB, AntScope2 could connect to
// the other one, also after a license update.
struct hid_device_info* HidAnalyzer::pickDevice(struct hid_device_info* devs, int prefix)
{
    const QString wanted = SelectionParameters::selected.id;
    struct hid_device_info* first = nullptr;
    for (struct hid_device_info* cur = devs; cur != nullptr; cur = cur->next) {
        if (cur->vendor_id != RE_VID || cur->product_id != RE_PID || cur->serial_number == nullptr)
            continue;
        const QString serial = QString::fromWCharArray(cur->serial_number);
        if (AnalyzerParameters::prefixFromSerial(serial) != prefix)
            continue;
        if (serial == wanted)
            return cur;
        if (first == nullptr)
            first = cur;
    }
    return first;
}

void HidAnalyzer::disconnectAnalyzer()
{

}

bool HidAnalyzer::closeHid(void)
{
    if(m_hidDevice != nullptr)
    {
        hid_close(m_hidDevice);
        m_hidDevice = nullptr;
        return true;
    }
    else
    {
        return false;
    }
}

//void HidAnalyzer::startMeasure(qint64 fqFrom, qint64 fqTo, int dotsNumber, bool frx)
//{
//    BaseAnalyzer::startMeasure(fqFrom, fqTo, dotsNumber, frx);
//}

//void HidAnalyzer::startMeasureOneFq(qint64 fqFrom, int dotsNumber, bool frx)
//{
//    BaseAnalyzer::startMeasureOneFq(fqFrom, dotsNumber, frx);
//}
bool HidAnalyzer::refreshConnection()
{
    return connectAnalyzer();
}
