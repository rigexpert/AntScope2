#include "filedialog.h"
#include "style.h"

#include <QFileInfo>
#include <QRegularExpression>

namespace {
// A file as "dir" (the last file saved or opened, as AntScope2 keeps it): open its folder and
// select it. QFileDialog::setDirectory() with a file shows an empty "Look in".
void setStart(QFileDialog &dlg, const QString &dir)
{
    const QFileInfo fi(dir);
    if (!dir.isEmpty() && !fi.isDir() && (fi.isFile() || !fi.suffix().isEmpty())) {
        dlg.setDirectory(fi.absolutePath());
        dlg.selectFile(fi.fileName());
    } else {
        dlg.setDirectory(dir);
    }
}

// "Look in" and "Files of type" as the other combo boxes of AntScope2 (they were grey on grey)
QString dialogStyle()
{
    return Style::dialog() + Style::pushButton() + Style::comboBox();
}

// "AntScope2 (*.asd )" -> "asd": a name typed without extension gets it, so that the file is
// listed (and opened) with the same filter later
QString defaultSuffix(const QString &filter)
{
    const QRegularExpressionMatch m = QRegularExpression(QStringLiteral("\\*\\.(\\w+)")).match(filter);
    return m.hasMatch() ? m.captured(1) : QString();
}
}

FileDialog::FileDialog(QObject *parent)
    : QObject{parent}
{}

QString FileDialog::getOpenFileName(QWidget *parent,
                               const QString &caption,
                               const QString &dir,
                               const QString &filter,
                               QString *selectedFilter)
{
    Q_UNUSED(selectedFilter)
    QString name;
    QFileDialog dlg(parent);
    dlg.setOption(QFileDialog::DontUseNativeDialog, true);
    dlg.setWindowTitle(caption);
    dlg.setNameFilter(filter);
    setStart(dlg, dir);
    dlg.setAcceptMode(QFileDialog::AcceptOpen);
    dlg.setStyleSheet(dialogStyle());

    if (dlg.exec() == QDialog::Accepted) {
        name = dlg.selectedFiles().first();
    }
    return name;
}

QString FileDialog::getSaveFileName(QWidget *parent,
                               const QString &caption,
                               const QString &dir,
                               const QString &filter,
                               QString *selectedFilter)
{
    Q_UNUSED(selectedFilter)
    QString name;
    QFileDialog dlg(parent);
    dlg.setOption(QFileDialog::DontUseNativeDialog, true);
    dlg.setWindowTitle(caption);
    dlg.setNameFilter(filter);
    setStart(dlg, dir);
    dlg.setAcceptMode(QFileDialog::AcceptSave);
    dlg.setDefaultSuffix(defaultSuffix(filter));
    dlg.setStyleSheet(dialogStyle());

    if (dlg.exec() == QDialog::Accepted) {
        name = dlg.selectedFiles().first();
    }
    return name;
}

QString FileDialog::getExistingDirectory(QWidget *parent,
                                    const QString &caption,
                                    const QString &dir,
                                    QFileDialog::Options options)
{
    QString name;
    QFileDialog dlg(parent);
    dlg.setFileMode(QFileDialog::Directory);
    dlg.setOption(QFileDialog::DontUseNativeDialog, true);
    dlg.setOption(QFileDialog::ShowDirsOnly, true);
    dlg.setOption(QFileDialog::DontResolveSymlinks, true);
    dlg.setWindowTitle(caption);
    dlg.setDirectory(dir);
    dlg.setOptions(options);

    QString style;
    style += Style::dialog();
    style += Style::pushButton();
    dlg.setStyleSheet(style);

    if (dlg.exec() == QDialog::Accepted) {
        name = dlg.selectedFiles().first();
    }

    return name;
}

