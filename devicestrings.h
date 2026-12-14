#ifndef DEVICESTRINGS_H
#define DEVICESTRINGS_H

// Strings that come from the analyzer (serial number, names of the measurements saved in it)
// and end up in names of files or folders. A device - faulty, emulated or tampered with - can
// send "..\..\x" or a full path, and the program would then write outside its own folder.
// (Task "Next AntScope2 release for Windows", section 1: paths formed from device data.)

#include <QString>

/** One file or folder name from device data: no path separators, no "..", no characters
 *  Windows does not accept, no trailing dots or spaces; at most 64 characters; never empty. */
inline QString safeFileName(const QString& raw, const QString& fallback = QStringLiteral("unnamed"))
{
    QString out;
    out.reserve(raw.size());
    for (const QChar ch : raw) {
        const ushort u = ch.unicode();
        const bool bad = u < 0x20 || ch == QLatin1Char('/') || ch == QLatin1Char('\\')
                      || ch == QLatin1Char(':') || ch == QLatin1Char('*') || ch == QLatin1Char('?')
                      || ch == QLatin1Char('"') || ch == QLatin1Char('<') || ch == QLatin1Char('>')
                      || ch == QLatin1Char('|');
        out.append(bad ? QLatin1Char('_') : ch);
    }
    while (out.startsWith(QLatin1Char('.')))
        out.remove(0, 1);
    while (out.endsWith(QLatin1Char('.')) || out.endsWith(QLatin1Char(' ')))
        out.chop(1);
    out = out.trimmed().left(64);
    return out.isEmpty() ? fallback : out;
}

#endif // DEVICESTRINGS_H
