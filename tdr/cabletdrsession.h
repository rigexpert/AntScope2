#ifndef CABLETDRSESSION_H
#define CABLETDRSESSION_H

// Cable TDR (TDR_v2): the sequence of sweeps behind one press of "Measure", as on the Cable TDR
// screen of Android 2.52 (CableTdrActivity: startSweep, onSweepDone, startDcPass, calculate) and
// iOS (CableTdrViewController). Plain C++17, no Qt and no analyzer: it says which sweep to make
// next and takes the points back, so that it is checked on the internal corpus like the core.
//
//   length known:   sweep for the length -> [D5: once more with 2.2 L] -> result -> 100 kHz point -> result
//   length unknown: coarse sweep (longest range, 256 intervals) -> sweep for the length found -> ...
//
// D3: the 100 kHz point (device minimum) replaces the extrapolated 0 Hz value; if it fails, the
// result already shown stays. ECHO: analyze() removes the source match of the port as on Android.

#include "tdrcalculator.h"

#include <cstdint>
#include <optional>
#include <vector>

namespace tdr {

class CableTdrSession
{
public:
    /** As CableTdrActivity. */
    static constexpr double RANGE_MARGIN = 1.25;   // range = 1.25 L ...
    static constexpr double MIN_MARGIN_M = 3.0;    // ... but at least L + 3 m
    static constexpr double MIN_LENGTH_M = 2.0;    // shortest length planned for
    static constexpr double MIN_GAMMA = 0.1;
    static constexpr double FIRST_MIN_CHANGE = 0.05;
    static constexpr int COARSE_INTERVALS = 256;
    /** Fast, Normal, Fine. */
    static constexpr int QUALITY_INTERVALS[3] = {256, 512, 1000};
    /** The 100 kHz point is asked with this span (see afterResult()), not with SW0. */
    static constexpr int64_t LOW_POINT_SPAN_HZ = 2000;
    /** Largest number of points asked from an analyzer (FRX 2000). */
    static constexpr int MAX_POINTS = 2001;

    /** What the analyzer can do. */
    struct Device {
        int64_t minHz = 100000;
        int64_t maxHz = 30000000;
        int maxPoints = 1001;
    };

    /** What the user entered. */
    struct Input {
        bool unknownLength = false;
        double lengthM = 25;       // physical length, m (ignored when unknownLength)
        double vf = 0.66;
        double z0 = 50;            // cable impedance; not 50 Ohm (> 2 Ohm off): D5 range from the start
        int quality = 1;           // 0 Fast, 1 Normal, 2 Fine
    };

    /** One sweep to make: FRX with `intervals` (points - 1) from startHz to stopHz. */
    struct Request {
        int64_t startHz = 0, stopHz = 0;
        int intervals = 0;
        bool lowPoint = false;     // D3: the point at the device minimum (first of two, LOW_POINT_SPAN_HZ apart)
        TdrCalculator::Plan plan;  // the plan of a TDR sweep (not set for the low point)
    };

    /** A sweep as measured: frequencies Hz, R, X. */
    struct Sweep {
        std::vector<double> f, r, x;
    };

    /** The TDR of a sweep, as on the screen (TdrCorpus.run). */
    struct Analysis {
        std::optional<TdrCalculator::Result> res;
        std::optional<TdrCalculator::End> end;
        std::optional<TdrCalculator::Reflection> first;
        double vf = 0, z0 = 50;
        double resolutionM = 0;    // grid resolution c * vf / (2 * span)
        double skipM = 0;          // connector zone: max(0.3, 2 * resolution)
        bool nearEnd = false;      // UNKNOWN_SHORT: the end is inside the skip zone (end, first: empty)
        std::optional<TdrCalculator::SourceMatch> sourceMatch; // ECHO: removed, or empty
    };

    enum class State {
        Idle,
        Coarse,      // waiting for the coarse sweep (length unknown)
        Fine,        // waiting for the sweep for the length (or the D5 one)
        LowPoint,    // result ready, waiting for the 100 kHz point
        Done,
        Failed       // too few points: see failedPoints()
    };

    /** Plan for a length; lengthM <= 0: the longest range the device allows. */
    static TdrCalculator::Plan makePlan(const Device &dev, double vf, double lengthM, int intervals,
                                        bool mismatched);

    /** The TDR of a sweep with the screen's settings, then once more without the source match (ECHO). */
    static Analysis analyze(const Sweep &s, const std::optional<TdrCalculator::LowPoint> &low,
                            double vf, double z0);

    /** D5: the level of the cable near the input is not that of a 50 Ohm cable. */
    static bool inputMismatched(const Analysis &a);

    /** Starts the sequence; returns the first sweep to make. */
    Request start(const Input &in, const Device &dev);

    /**
     * The points of the sweep asked last. Returns the next sweep to make, or empty: the sequence
     * is over (state() Done or Failed). For the low point only the first point is used.
     */
    std::optional<Request> onSweep(const Sweep &s);

    /** The analyzer gave no data (stopped, error, disconnected): keep what is there. */
    void abort();

    /** Same sweep, other VF or Z0 (Find VF, a cable from the list): no new measurement. */
    bool recompute(double vf, double z0);

    /** A sweep opened from a file becomes the result (no plan, no measurement). */
    bool load(const Sweep &s, const std::optional<TdrCalculator::LowPoint> &low, double vf, double z0);

    State state() const { return m_state; }
    bool busy() const { return m_state == State::Coarse || m_state == State::Fine || m_state == State::LowPoint; }
    const Request &request() const { return m_request; }
    /** The plan of the sweep the result comes from. */
    const TdrCalculator::Plan &plan() const { return m_plan; }
    const Analysis &analysis() const { return m_analysis; }
    bool hasResult() const { return m_analysis.res.has_value(); }
    /** The sweep of the result (saved as .asd) and its 100 kHz point. */
    const Sweep &sweep() const { return m_sweep; }
    const std::optional<TdrCalculator::LowPoint> &lowPoint() const { return m_low; }
    /** Points received when the sweep had fewer than MIN_POINTS (State::Failed). */
    int failedPoints() const { return m_failedPoints; }
    /** Length unknown: the length found (to put into the length field), else 0. */
    double foundLengthM() const { return m_foundLengthM; }
    /** D5 was applied: the cable is not matched to 50 Ohm. */
    bool mismatched() const { return m_mismatched; }

private:
    Request tdrRequest(const TdrCalculator::Plan &p);
    std::optional<Request> afterResult();
    std::optional<Request> finish();

    Input m_in;
    Device m_dev;
    State m_state = State::Idle;
    Request m_request;
    TdrCalculator::Plan m_plan;
    Sweep m_sweep;
    std::optional<TdrCalculator::LowPoint> m_low;
    Analysis m_analysis;
    bool m_mismatched = false;
    int m_failedPoints = 0;
    double m_foundLengthM = 0;
};

} // namespace tdr

#endif // CABLETDRSESSION_H
