// Cable TDR (TDR_v2): .asd read / write. See cabletdrfile.h.

#include "cabletdrfile.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace {
const qint64 MAX_FILE_BYTES = 8 * 1024 * 1024;     // as Android
}

bool CableTdrFile::read(const QString &path, CableTdrFile &out, QString *error)
{
    auto fail = [error](const QString &e) {
        if (error)
            *error = e;
        return false;
    };
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return fail(file.errorString());
    if (file.size() > MAX_FILE_BYTES)
        return fail(QStringLiteral("file too large"));
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &pe);
    if (!doc.isObject())
        return fail(pe.errorString());
    const QJsonObject o = doc.object();
    const QJsonArray arr = o.value("Measurements").toArray();
    if (arr.size() < tdr::TdrCalculator::MIN_POINTS)
        return fail(QStringLiteral("%1 points").arg(arr.size()));
    CableTdrFile f;
    for (const QJsonValue &v : arr) {
        const QJsonObject p = v.toObject();
        if (!p.value("fq").isDouble() || !p.value("r").isDouble() || !p.value("x").isDouble())
            return fail(QStringLiteral("bad point"));
        f.sweep.f.push_back(p.value("fq").toDouble() * 1e6);
        f.sweep.r.push_back(p.value("r").toDouble());
        f.sweep.x.push_back(p.value("x").toDouble());
    }
    const QJsonObject lp = o.value("TdrLowPoint").toObject();
    if (lp.value("fq").isDouble() && lp.value("r").isDouble() && lp.value("x").isDouble())
        f.low = tdr::TdrCalculator::LowPoint{lp.value("fq").toDouble() * 1e6, lp.value("r").toDouble(),
                                             lp.value("x").toDouble()};
    f.vf = o.value("TdrVf").toDouble(0);
    f.z0 = o.value("TdrCableZ0").toDouble(0);
    f.cable = o.value("TdrCable").toString();
    f.lengthM = o.value("TdrLength").toDouble(0);
    f.analyzer = o.value("Analyzer").toString();
    f.minKHz = qint64(o.value("MinFq").toDouble(0));
    f.maxKHz = qint64(o.value("MaxFq").toDouble(0));
    f.name = QFileInfo(path).completeBaseName();
    out = f;
    return true;
}

bool CableTdrFile::write(const QString &path, QString *error) const
{
    QJsonObject o;
    if (!analyzer.isEmpty())
        o["Analyzer"] = analyzer;
    if (minKHz > 0 || maxKHz > 0) {
        o["MinFq"] = double(minKHz);
        o["MaxFq"] = double(maxKHz);
    }
    o["DotsNumber"] = int(sweep.f.size());
    if (vf > 0)
        o["TdrVf"] = vf;
    if (z0 > 0)
        o["TdrCableZ0"] = z0;
    o["TdrCable"] = cable;
    o["TdrLength"] = lengthM;
    if (low) {
        QJsonObject lp;
        lp["fq"] = low->fHz / 1e6;                  // MHz, as "Measurements"
        lp["r"] = low->r;
        lp["x"] = low->x;
        o["TdrLowPoint"] = lp;
    }
    QJsonArray arr;
    for (size_t i = 0; i < sweep.f.size(); i++) {
        QJsonObject p;
        p["fq"] = sweep.f[i] / 1e6;
        p["r"] = sweep.r[i];
        p["x"] = sweep.x[i];
        arr.append(p);
    }
    o["Measurements"] = arr;
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error)
            *error = file.errorString();
        return false;
    }
    const QByteArray data = QJsonDocument(o).toJson(QJsonDocument::Compact);
    if (file.write(data) != data.size()) {
        if (error)
            *error = file.errorString();
        return false;
    }
    return true;
}
