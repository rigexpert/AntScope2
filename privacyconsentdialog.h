#ifndef PRIVACYCONSENTDIALOG_H
#define PRIVACYCONSENTDIALOG_H

// Notice and consent before personal data are sent to the RigExpert registration server
// (task "Next AntScope2 release for Windows", section 2; texts approved 24.11.2026).
//
// One dialog for the three operations: registration of AntScope2 (text A), registration of a
// Match analyzer (B1) and update of its license (B2). It shows the values that will be sent,
// the notice, a consent box that is never ticked in advance and Send, enabled only with the box
// ticked and the required fields filled. Cancel, the close button and Esc send nothing.
// Accepting records the consent (text version, language, time, operation; no personal data)
// in [Privacy] of AntScope2.ini.

#include <QDialog>
#include <QList>

class QCheckBox;
class QFormLayout;
class QLineEdit;
class QPushButton;

class PrivacyConsentDialog : public QDialog
{
    Q_OBJECT

public:
    enum Operation { AppRegistration, MatchRegistration, MatchLicense };

    /** Version of the notice texts: a new version asks again even those who agreed before. */
    static constexpr int TEXT_VERSION = 1;

    explicit PrivacyConsentDialog(Operation op, QWidget *parent = nullptr);

    /** A row of the data sent: read-only (from the analyzer) or entered here. */
    void addField(const QString &key, const QString &label, const QString &value,
                  bool editable = false, bool required = false, bool email = false);
    QString value(const QString &key) const;

    /** Key of the operation in [Privacy]: app_registration, match_registration, match_license. */
    static QString operationKey(Operation op);

public slots:
    void accept() override;

private:
    struct Field {
        QString key;
        QLineEdit *edit = nullptr;
        bool required = false;
        bool email = false;
    };
    QString noticeHtml() const;
    void updateSend();
    void recordConsent() const;

    Operation m_op;
    QFormLayout *m_form;
    QCheckBox *m_agree;
    QPushButton *m_send;
    QList<Field> m_fields;
};

#endif // PRIVACYCONSENTDIALOG_H
