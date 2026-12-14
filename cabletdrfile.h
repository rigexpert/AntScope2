#ifndef CABLETDRFILE_H
#define CABLETDRFILE_H

// Cable TDR (TDR_v2): a sweep as .asd, the same file as the Cable TDR screen of Android / iOS writes
// (CableTdrActivity.saveSweep / FileASD.exportFile): "Measurements" (fq MHz, r, x) and "DotsNumber"
// as AntScope2 itself, so that the SWR table opens it too, plus the fields that recompute exactly
// what the screen showed: "TdrLowPoint" (D3), "TdrVf", "TdrCableZ0", "TdrCable", "TdrLength",
// and "Analyzer", "MinFq", "MaxFq" (kHz). Other programs ignore the extra fields.

#include "tdr/cabletdrsession.h"

#include <QString>
#include <optional>

struct CableTdrFile {
    QString name;                                   // file name without extension (legend)
    tdr::CableTdrSession::Sweep sweep;              // Hz, Ohm
    std::optional<tdr::TdrCalculator::LowPoint> low;
    double vf = 0;                                  // 0: not in the file
    double z0 = 0;                                  // 0: not in the file
    QString cable;                                  // cable from the list, empty: own
    double lengthM = 0;                             // -1: unknown, 0: not in the file
    QString analyzer;
    qint64 minKHz = 0, maxKHz = 0;

    /** Reads an .asd; false and *error if it is not a sweep of at least MIN_POINTS points. */
    static bool read(const QString &path, CableTdrFile &out, QString *error = nullptr);
    bool write(const QString &path, QString *error = nullptr) const;
};

#endif // CABLETDRFILE_H
