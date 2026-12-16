// Notice and consent before personal data are sent. See privacyconsentdialog.h.

#include "privacyconsentdialog.h"
#include "mainwindow.h"
#include "style.h"

#include <QCheckBox>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QFrame>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSettings>
#include <QVBoxLayout>

PrivacyConsentDialog::PrivacyConsentDialog(Operation op, QWidget *parent)
    : QDialog(parent)
    , m_op(op)
{
    setWindowTitle(tr("Personal data processing"));
    setModal(true);
    setStyleSheet(Style::dialog() + Style::label() + Style::lineEdit() + Style::checkBox() + Style::pushButton());
    setMinimumWidth(560);

    QVBoxLayout *main = new QVBoxLayout(this);

    QLabel *dataTitle = new QLabel(tr("Data to be sent:"), this);
    QFont f = dataTitle->font();
    f.setBold(true);
    dataTitle->setFont(f);
    main->addWidget(dataTitle);
    m_form = new QFormLayout();
    main->addLayout(m_form);

    QLabel *notice = new QLabel(noticeHtml(), this);
    notice->setTextFormat(Qt::RichText);
    notice->setWordWrap(true);
    notice->setTextInteractionFlags(Qt::TextBrowserInteraction);
    notice->setOpenExternalLinks(true);
    notice->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    notice->setAutoFillBackground(false);
    // the notice in a frame, apart from the data above and the consent below
    QFrame *frame = new QFrame(this);
    frame->setObjectName(QStringLiteral("noticeFrame"));
    frame->setStyleSheet(QStringLiteral("QFrame#noticeFrame { border: 1px solid rgb(86, 105, 158); "
                                        "border-radius: 5px; }"));
    QVBoxLayout *frameLayout = new QVBoxLayout(frame);
    frameLayout->setContentsMargins(8, 6, 8, 6);
    QScrollArea *scroll = new QScrollArea(frame);
    scroll->setWidget(notice);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setStyleSheet(QStringLiteral("QScrollArea, QScrollArea > QWidget > QWidget { background: transparent; border: none; }"));
    scroll->setMinimumHeight(260);
    frameLayout->addWidget(scroll);
    main->addWidget(frame, 1);

    // never ticked in advance: every opening asks again; bold, it is what the user decides
    m_agree = new QCheckBox(tr("I agree to the processing of the data listed above for this purpose."), this);
    m_agree->setChecked(false);
    QFont bold = m_agree->font();
    bold.setBold(true);
    m_agree->setFont(bold);
    main->addSpacing(4);
    main->addWidget(m_agree);

    QDialogButtonBox *buttons = new QDialogButtonBox(this);
    m_send = buttons->addButton(tr("Send"), QDialogButtonBox::AcceptRole);
    QPushButton *cancel = buttons->addButton(tr("Cancel"), QDialogButtonBox::RejectRole);
    // no default button: Enter in a field neither sends nor cancels
    m_send->setDefault(false);
    m_send->setAutoDefault(false);
    cancel->setDefault(false);
    cancel->setAutoDefault(false);
    main->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &PrivacyConsentDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_agree, &QCheckBox::toggled, this, &PrivacyConsentDialog::updateSend);
    updateSend();
}

QString PrivacyConsentDialog::operationKey(Operation op)
{
    switch (op) {
    case AppRegistration:
        return QStringLiteral("app_registration");
    case MatchRegistration:
        return QStringLiteral("match_registration");
    case MatchLicense:
        return QStringLiteral("match_license");
    }
    return QStringLiteral("unknown");
}

void PrivacyConsentDialog::addField(const QString &key, const QString &label, const QString &value,
                                    bool editable, bool required, bool email)
{
    Field fld;
    fld.key = key;
    fld.required = required;
    fld.email = email;
    fld.edit = new QLineEdit(value, this);
    fld.edit->setReadOnly(!editable);
    if (!editable)
        fld.edit->setFocusPolicy(Qt::NoFocus);
    m_form->addRow(label, fld.edit);
    connect(fld.edit, &QLineEdit::textChanged, this, &PrivacyConsentDialog::updateSend);
    m_fields.append(fld);
    updateSend();
}

QString PrivacyConsentDialog::value(const QString &key) const
{
    for (const Field &f : m_fields)
        if (f.key == key)
            return f.edit->text().trimmed();
    return QString();
}

void PrivacyConsentDialog::updateSend()
{
    static const QRegularExpression mail(QStringLiteral("^[A-Z0-9._%+-]+@[A-Z0-9.-]+\\.[A-Z]{2,}$"),
                                         QRegularExpression::CaseInsensitiveOption);
    bool ok = m_agree->isChecked();
    for (const Field &f : m_fields) {
        const QString v = f.edit->text().trimmed();
        if (f.required && v.isEmpty())
            ok = false;
        if (f.email && !v.isEmpty() && !mail.match(v).hasMatch())
            ok = false;
    }
    m_send->setEnabled(ok);
}

void PrivacyConsentDialog::accept()
{
    if (!m_send->isEnabled())
        return;                         // only an explicit Send with the box ticked
    recordConsent();
    QDialog::accept();
}

void PrivacyConsentDialog::recordConsent() const
{
    // what was agreed to and when; the personal data themselves are not stored here
    QSettings *set = MainWindow::m_mainWindow != nullptr ? MainWindow::m_mainWindow->settings() : nullptr;
    if (set == nullptr)
        return;
    set->beginGroup(QStringLiteral("Privacy"));
    const QString op = operationKey(m_op);
    set->setValue(op + "_version", TEXT_VERSION);
    //: Code of the language of this translation (en, uk, ja), recorded with the consent
    set->setValue(op + "_language", tr("en"));
    set->setValue(op + "_time", QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    set->endGroup();
    set->sync();
}

QString PrivacyConsentDialog::noticeHtml() const
{
    QString purpose, data, kept, refusal;
    switch (m_op) {
    case AppRegistration:
        purpose = tr("to register your copy of AntScope2 and to confirm your e-mail address.");
        data = tr("your name and e-mail address shown above, and the technical connection data (IP address) "
                  "that every Internet request carries.");
        kept = tr("They are kept until you ask us to delete them.");
        refusal = tr("nothing is sent. All measurement functions of AntScope2 keep working; the program may "
                     "remind you about registration later.");
        break;
    case MatchRegistration:
        purpose = tr("to register your Match analyzer to you, confirm your e-mail address and provide license "
                     "updates for this device.");
        data = tr("device model, serial number and license name shown above; your name, e-mail address and "
                  "purchase date, which you enter in the next step; and the technical connection data "
                  "(IP address) that every Internet request carries.");
        kept = tr("They are kept for the service life of the device.");
        refusal = tr("nothing is sent. The analyzer keeps working with its current license; the device is not "
                     "registered and license updates for it are not available.");
        break;
    case MatchLicense:
        purpose = tr("to check your license key and write the updated license into your Match analyzer.");
        data = tr("device model, serial number, license name and the license key shown above; during the update "
                  "the device exchanges encrypted license data with the server automatically; and the technical "
                  "connection data (IP address) that every Internet request carries.");
        kept = tr("They are kept for the service life of the device.");
        refusal = tr("nothing is sent. The analyzer keeps working with its current license; the license is not "
                     "updated.");
        break;
    }
    QString html;
    html += "<p><b>" + tr("Who processes your data:") + "</b> "
            + tr("Rig Expert Ukraine Ltd., Solom’yans’ka Square, 2, 03035, Kyiv, Ukraine; tel. +380 44 353 92 42; "
                 "e-mail office@rigexpert.com.") + "</p>";
    html += "<p><b>" + tr("Purpose:") + "</b> " + purpose + "</p>";
    html += "<p><b>" + tr("Data sent:") + "</b> " + data + "</p>";
    html += "<p><b>" + tr("How:") + "</b> "
            + tr("over an encrypted (HTTPS) connection to the RigExpert registration server. The data are "
                 "available to RigExpert staff and are not sold or passed to third parties for marketing.")
            + " " + kept + "</p>";
    html += "<p><b>" + tr("Your rights:") + "</b> "
            + tr("to see, correct or delete your data, or to withdraw this consent, write to office@rigexpert.com.")
            + "</p>";
    html += "<p><b>" + tr("If you do not agree:") + "</b> " + refusal + "</p>";
    return html;
}
