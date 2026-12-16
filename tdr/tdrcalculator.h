#ifndef TDRCALCULATOR_H
#define TDRCALCULATOR_H

// Cable TDR (TDR_v2): time-domain reflectometry from a frequency sweep (R, X at each frequency).
//
// Line-by-line port of the Android reference, TdrCalculator.java (antscope-android master, 2.52),
// the same way as TdrKit (iOS, TdrCalculator.swift). Plain C++17, no Qt, so that it is checked on
// the internal corpus of real sweeps against the golden output of the Java code.
//
// Port rules:
//  - Java Math.round(double) -> jround() = floor(x + 0.5) (not std::round: -2.5 -> -2);
//  - Java (int) / (long) of a double -> jint() / jlong(): truncation, NaN -> 0, saturation;
//  - Java null -> std::optional / empty vector;
//  - the order of floating point operations is kept as in Java.
//
// Distance range of the result is c * VF / (2 * df): it depends on the frequency step only.
// Resolution is about c * VF / (2 * span) (wider with the Hamming window).

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace tdr {

class TdrCalculator
{
public:
    static constexpr double C = 299792458.0;
    static constexpr double Z0_DEVICE = 50.0;
    /** Upper limit of the |Z| curve, Ohm (open end). */
    static constexpr double Z_MAX = 10000;

    /** Sweep plan for a wanted distance range. Frequencies in Hz. */
    struct Plan {
        int64_t startHz = 0, stopHz = 0; // FRX start / stop
        int intervals = 0;               // FRX resolution (points - 1)
        double rangeM = 0;               // distance range of the result
        double resolutionM = 0;          // approximate resolution
        bool rangeLimited = false;       // wanted range longer than the device allows (df at device minimum)
        bool bandLimited = false;        // device max frequency reached: fewer points, same range
        bool rangeExtended = false;      // MIN_POINTS: band-limited below MIN_POINTS, range made longer

        int64_t centerKHz() const { return (startHz + stopHz) / 2000; }
        int64_t spanKHz() const { return (stopHz - startHz) / 1000; }
    };

    /** A point measured below the sweep (device minimum): f Hz, R, X. */
    struct LowPoint {
        double fHz = 0, r = 0, x = 0;
    };

    /** Result of compute(). Index i corresponds to distance i * stepM. */
    struct Result {
        std::vector<double> impulse; // impulse response (reflection per sample)
        std::vector<double> step;    // step response (accumulated reflection, -1 .. +1)
        std::vector<double> z;       // impedance from the step response, Ohm
        double stepM = 0;            // distance per sample, m
        double rangeM = 0;           // stepM * length, m
        int length = 0;              // samples to show (one range, without the wrapped-around tail)
        double dcGamma = 0;          // reflection extrapolated to 0 Hz (cable loss is negligible there)
        int preSamples = 0;          // K: samples before 0 m (end of the record) already in step[0]
        /** RESONANCE: deepest notch of |Gamma(f)| below a smooth cable-loss fit, dB (<= 0); 0 if too few points. */
        double resonanceDipDb = 0;
    };

    /** What the strongest reflection looks like. */
    enum class Termination {
        OPEN,    // strong step up, steady after the edge
        SHORT,   // strong step down, steady after the edge
        LOAD,    // weak steady step: a resistance other than Z0 (|gamma| below MIN_OPEN_SHORT)
        COMPLEX  // the level keeps changing after the edge: capacitance, inductance, antenna
    };
    static const char *terminationName(Termination t);

    /** The strongest reflection (cable end or fault). */
    struct End {
        double distanceM = 0; // 50 % crossing of the step edge, interpolated
        double gamma = 0;     // step change across the edge: +1 open, -1 short
        bool open = false;    // gamma > 0
        Termination termination = Termination::LOAD;
        /** OPEN or SHORT: a clean step to a strong, steady level - the end can be used to find VF. */
        bool goodForVf = false;
    };

    /** A reflection before the strongest one (cable junction, connector, the feed point of an antenna). */
    struct Reflection {
        double distanceM = 0; // impulse peak, interpolated
        double change = 0;    // step change across it: < 0 lower impedance, > 0 higher
    };

    /** ECHO: e11(f) = c0 + c1 f / fmax as {c0, Re c1, Im c1}. */
    using SourceMatch = std::array<double, 3>;

    /** Sweep data with the source match removed (removeSourceMatch). */
    struct Sweep {
        std::vector<double> r, x;
        std::optional<LowPoint> low;
    };

    // ---------------------------------------------------------------- constants

    /** OPEN / SHORT: |reflection| at 0 Hz, where cable loss is negligible. */
    static constexpr double MIN_OPEN_SHORT_DC = 0.8;
    /** And a clearly visible edge. */
    static constexpr double MIN_OPEN_SHORT_STEP = 0.3;
    /** ECHO: largest source match accepted from the fit (measured: up to 0.14 with a UHF adapter). */
    static constexpr double MAX_SOURCE_MATCH = 0.2;
    /** ECHO: echoRemoved() limits - echo left, step change before the echo, spread of the shift after it. */
    static constexpr double ECHO_LEFT = 0.35;
    static constexpr double ECHO_PRE_TOL = 0.012;
    static constexpr double ECHO_PRE_OFFSET = 0.02;
    static constexpr double ECHO_POST_TOL = 0.012;
    /** Fewest sweep points compute() works with; plan() keeps at least this many. */
    static constexpr int MIN_POINTS = 16;
    /** UNKNOWN_SHORT: step right after the skip zone differs from the cable level by this much. */
    static constexpr double NEAR_END_LEVEL = 0.5;
    /** After the edge the step must stay within this of its level (dispersion of a lossy cable: ~0.1). */
    static constexpr double MAX_SETTLE_DEVIATION = 0.2;
    /** LOSSY_COMPLEX: creep of an open / short behind a lossy cable towards the 0 Hz level. */
    static constexpr double MAX_CREEP_DEVIATION = 0.35;
    static constexpr double CREEP_TOLERANCE = 0.09;
    /** RESONANCE: band for resonanceDipDb and the notch that makes an open / short COMPLEX. */
    static constexpr double RESONANCE_MIN_HZ = 1e6;
    static constexpr double RESONANCE_MAX_HZ = 500e6;
    static constexpr double MAX_RESONANCE_DIP_DB = -5.0;
    /** D5: range of at least this * L for a cable not matched to 50 Ohm. */
    static constexpr double MISMATCH_RANGE_FACTOR = 2.2;
    /** |step| inside the cable above this: the cable is not matched to 50 Ohm. */
    static constexpr double INPUT_MISMATCH = 0.05;

    // ---------------------------------------------------------------- API

    /**
     * Harmonic grid f_k = k * df (k = 1 .. intervals + 1) covering at least wantedRangeM.
     * df is rounded down to an even number of kHz, so that the FRX centre is a whole kHz.
     */
    static Plan plan(double wantedRangeM, double vf, int64_t devMinHz, int64_t devMaxHz,
                     int devMaxPoints, int wantedIntervals);

    /**
     * @param fqHz frequencies, ascending, equally spaced
     * @param r    resistance, Ohm
     * @param x    reactance, Ohm
     * @param vf   velocity factor used for the distance axis
     * @param z0   cable impedance: not used for |Z| (D1), kept for the callers
     * @param low  point measured below the sweep (device minimum), D3
     * @return empty if fewer than MIN_POINTS points or the grid is not ascending
     */
    static std::optional<Result> compute(const std::vector<double> &fqHz, const std::vector<double> &r,
                                         const std::vector<double> &x, double vf, double z0,
                                         const std::optional<LowPoint> &low = std::nullopt);

    /** Strongest reflection beyond skipM in the first maxM metres; empty: no clear reflection. */
    static std::optional<End> findEnd(const Result &res, double skipM, double maxM, double minGamma);

    /** UNKNOWN_SHORT: is the end already inside the skip zone? */
    static bool endBeforeSkip(const Result &res, double skipM, double resolutionM, double z0);

    /** ECHO: source match of the port from the echo at 2 L - range; empty: nothing to correct. */
    static std::optional<SourceMatch> sourceMatch(const std::vector<double> &fqHz, const std::vector<double> &r,
                                                  const std::vector<double> &x, double vf, double z0,
                                                  const std::optional<LowPoint> &low, const Result &res,
                                                  const std::optional<End> &end, double resolutionM,
                                                  double skipM);

    /** ECHO: R, X (and the low point) with the source match removed: G = Gm / (1 + e11(f) Gm). */
    static Sweep removeSourceMatch(const std::vector<double> &fqHz, const std::vector<double> &r,
                                   const std::vector<double> &x, const std::optional<LowPoint> &low,
                                   const SourceMatch &c);

    /** ECHO: keep the corrected result only if it removed the echo and nothing else. */
    static bool echoRemoved(const Result &before, const Result &after, const std::optional<End> &end,
                            double resolutionM, double skipM);

    /** First place after skipM where the step changes by more than minChange, clearly before end. */
    static std::optional<Reflection> findFirst(const Result &res, const std::optional<End> &end, double skipM,
                                               double resolutionM, double gapM, double minChange);

    /** Mean step between fromM and toM (the level of the cable itself near the input). */
    static double level(const Result &res, double fromM, double toM);

    /** VF from a known cable length and the length measured with vfUsed. */
    static double velocityFactor(double vfUsed, double knownLengthM, double measuredLengthM);

    /** RESONANCE: deepest notch of |Gamma(f)| below a smooth loss fit, dB (<= 0). */
    static double resonanceDipDb(const std::vector<double> &fqHz, const std::vector<double> &r,
                                 const std::vector<double> &x);

    /** Change of the mean step level across atM: 2 cells each side, a cell away. */
    static double levelChange(const Result &res, double atM, double resolutionM);

    /** In-place inverse FFT (radix 2), normalised by 1/length. */
    static void ifft(std::vector<double> &re, std::vector<double> &im);

    // ---------------------------------------------------------------- Java semantics

    /** Java Math.round(double): floor(x + 0.5), as int. */
    static int jround(double x);
    /** Java (int) cast of a double: truncation towards zero, NaN -> 0, saturation. */
    static int jint(double x);
    /** Java (long) cast of a double. */
    static int64_t jlong(double x);
};

} // namespace tdr

#endif // TDRCALCULATOR_H
