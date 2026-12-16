// Cable TDR (TDR_v2) core. Line-by-line port of TdrCalculator.java (antscope-android master, 2.52);
// comments with the reasons (D1-D5, ECHO, RESONANCE, ...) are kept from the Java reference.

#include "tdrcalculator.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace tdr {

namespace {

const double PI = 3.14159265358979323846; // Java Math.PI

double wrap(double a)
{
    while (a > PI) a -= 2 * PI;
    while (a < -PI) a += 2 * PI;
    return a;
}

double mean(const std::vector<double> &a, int from, int to)
{
    if (to <= from)
        return a[from];
    double s = 0;
    for (int i = from; i < to; i++)
        s += a[i];
    return s / (to - from);
}

double signum(double v)
{
    if (v > 0) return 1.0;
    if (v < 0) return -1.0;
    return v; // 0, -0, NaN as Java Math.signum
}

/** Gaussian elimination with partial pivoting; a = [3][4] augmented. */
std::optional<std::array<double, 3>> solve3(std::array<std::array<double, 4>, 3> a)
{
    for (int col = 0; col < 3; col++) {
        int piv = col;
        for (int i = col + 1; i < 3; i++)
            if (std::abs(a[i][col]) > std::abs(a[piv][col]))
                piv = i;
        if (std::abs(a[piv][col]) < 1e-12)
            return std::nullopt;
        std::swap(a[col], a[piv]);
        for (int i = 0; i < 3; i++) {
            if (i == col)
                continue;
            double m = a[i][col] / a[col][col];
            for (int j = col; j < 4; j++)
                a[i][j] -= m * a[col][j];
        }
    }
    return std::array<double, 3>{a[0][3] / a[0][0], a[1][3] / a[1][1], a[2][3] / a[2][2]};
}

/** Gamma (re, im) of R + jX against Z0_DEVICE. */
std::array<double, 2> gamma(double r, double x)
{
    const double Z = TdrCalculator::Z0_DEVICE;
    double nr = r - Z, dr = r + Z, dd = dr * dr + x * x;
    return {(nr * dr + x * x) / dd, (x * dr - nr * x) / dd};
}

/** R, X of a reflection coefficient against Z0_DEVICE. */
std::array<double, 2> impedance(double gr, double gi)
{
    const double Z = TdrCalculator::Z0_DEVICE;
    double er = 1 - gr, ei = -gi, ee = er * er + ei * ei;
    return {Z * ((1 + gr) * er + gi * ei) / ee, Z * (gi * er - (1 + gr) * ei) / ee};
}

std::array<double, 2> basisPoint(double r, double x, double fRel, int k)
{
    std::array<double, 2> g = gamma(r, x);
    double sr = g[0] * g[0] - g[1] * g[1], si = 2 * g[0] * g[1];
    double m = k == 0 ? 1 : fRel;
    return k == 2 ? impedance(-si * m, sr * m) : impedance(sr * m, si * m);
}

/** k = 0: Gm^2; 1: Gm^2 f / fmax; 2: j Gm^2 f / fmax - as R, X and the low point. */
TdrCalculator::Sweep sourceMatchBasis(const std::vector<double> &fqHz, const std::vector<double> &r,
                                      const std::vector<double> &x, const std::optional<TdrCalculator::LowPoint> &low,
                                      double fmax, int k)
{
    const size_t n = fqHz.size();
    TdrCalculator::Sweep s;
    s.r.resize(n);
    s.x.resize(n);
    for (size_t i = 0; i < n; i++) {
        std::array<double, 2> z = basisPoint(r[i], x[i], fqHz[i] / fmax, k);
        s.r[i] = z[0];
        s.x[i] = z[1];
    }
    if (low) {
        std::array<double, 2> z = basisPoint(low->r, low->x, low->fHz / fmax, k);
        s.low = TdrCalculator::LowPoint{low->fHz, z[0], z[1]};
    }
    return s;
}

std::array<double, 2> removeSourceMatchPoint(double r, double x, const TdrCalculator::SourceMatch &c, double fRel)
{
    double er = c[0] + c[1] * fRel, ei = c[2] * fRel;
    std::array<double, 2> g = gamma(r, x);
    double dr = 1 + er * g[0] - ei * g[1], di = er * g[1] + ei * g[0];
    double dd = dr * dr + di * di;
    return impedance((g[0] * dr + g[1] * di) / dd, (g[1] * dr - g[0] * di) / dd);
}

/** after - before over [a, b): within tol of its median, the median within maxOffset. */
bool shiftOnly(const TdrCalculator::Result &before, const TdrCalculator::Result &after, int a, int b,
               double tol, double maxOffset)
{
    if (b <= a)
        return true;
    std::vector<double> diff(b - a);
    for (int i = a; i < b; i++)
        diff[i - a] = after.step[i] - before.step[i];
    std::vector<double> sorted = diff;
    std::sort(sorted.begin(), sorted.end());
    double median = sorted[sorted.size() / 2];
    if (std::abs(median) > maxOffset)
        return false;
    for (double v : diff)
        if (std::abs(v - median) > tol)
            return false;
    return true;
}

/** LOSSY_COMPLEX: the step after the edge only creeps towards the 0 Hz level. */
bool creepsToDc(const TdrCalculator::Result &res, int peak, int w, int s0, int s1,
                double before, double after, double gamma)
{
    double sg = signum(res.dcGamma);
    if (sg == 0 || signum(gamma) != sg || std::abs(res.dcGamma) < TdrCalculator::MIN_OPEN_SHORT_DC)
        return false;
    for (int k = s0; k <= s1; k++) {
        if (sg * (res.step[k] - res.dcGamma) > TdrCalculator::CREEP_TOLERANCE) // overshoot beyond the 0 Hz level
            return false;
        if (sg * (after - res.step[k]) > TdrCalculator::CREEP_TOLERANCE)       // falls back
            return false;
    }
    for (int k = std::max(0, peak - 4 * w); k <= peak; k++)
        if (sg * (before - res.step[k]) > TdrCalculator::CREEP_TOLERANCE)      // swings the other way first
            return false;
    return true;
}

} // namespace

// ---------------------------------------------------------------- Java semantics

int TdrCalculator::jround(double x)
{
    return jint(std::floor(x + 0.5));
}

int TdrCalculator::jint(double x)
{
    if (std::isnan(x))
        return 0;
    if (x >= static_cast<double>(std::numeric_limits<int>::max()))
        return std::numeric_limits<int>::max();
    if (x <= static_cast<double>(std::numeric_limits<int>::min()))
        return std::numeric_limits<int>::min();
    return static_cast<int>(x); // truncation towards zero, as Java
}

int64_t TdrCalculator::jlong(double x)
{
    if (std::isnan(x))
        return 0;
    if (x >= 9.2233720368547758e18)
        return std::numeric_limits<int64_t>::max();
    if (x <= -9.2233720368547758e18)
        return std::numeric_limits<int64_t>::min();
    return static_cast<int64_t>(x);
}

const char *TdrCalculator::terminationName(Termination t)
{
    switch (t) {
    case Termination::OPEN: return "OPEN";
    case Termination::SHORT: return "SHORT";
    case Termination::LOAD: return "LOAD";
    case Termination::COMPLEX: return "COMPLEX";
    }
    return "?";
}

// ---------------------------------------------------------------- plan

TdrCalculator::Plan TdrCalculator::plan(double wantedRangeM, double vf, int64_t devMinHz, int64_t devMaxHz,
                                        int devMaxPoints, int wantedIntervals)
{
    Plan p;
    double df = C * vf / (2.0 * wantedRangeM);
    int64_t dfHz = jlong(df / 2000.0) * 2000LL;                 // even kHz, rounded down -> range >= wanted
    int64_t minDf = ((devMinHz + 1999) / 2000) * 2000LL;        // grid must start at or above the device minimum
    if (dfHz < minDf) {
        dfHz = minDf;
        p.rangeLimited = true;
    }
    int n = std::min(wantedIntervals, devMaxPoints - 1);
    int64_t maxN = (devMaxHz / dfHz) - 1;                       // f_(n+1) = (n+1)*df <= device max
    if (n > maxN) {
        n = static_cast<int>(maxN);
        p.bandLimited = true;
    }
    if (n < MIN_POINTS - 1) {
        // MIN_POINTS: a short cable on a narrow analyzer (2 m on 230 MHz: 8 points) gives no result
        // at all. A smaller step reaches the same device maximum with MIN_POINTS points: the same
        // resolution, a longer range.
        int64_t df16 = ((devMaxHz / MIN_POINTS) / 2000) * 2000LL;
        if (df16 >= minDf && MIN_POINTS - 1 <= devMaxPoints - 1) {
            dfHz = df16;
            n = MIN_POINTS - 1;
            p.rangeExtended = true;
        }
    }
    p.intervals = n;
    p.startHz = dfHz;
    p.stopHz = dfHz * (n + 1);
    p.rangeM = C * vf / (2.0 * static_cast<double>(dfHz));
    p.resolutionM = C * vf / (2.0 * static_cast<double>(p.stopHz - p.startHz));
    return p;
}

// ---------------------------------------------------------------- compute

std::optional<TdrCalculator::Result> TdrCalculator::compute(const std::vector<double> &fqHz,
                                                            const std::vector<double> &r,
                                                            const std::vector<double> &x, double vf, double z0,
                                                            const std::optional<LowPoint> &low)
{
    (void)z0; // D1: not used for |Z| any more, kept for the callers
    const int n = static_cast<int>(fqHz.size());
    if (n < MIN_POINTS || static_cast<int>(r.size()) != n || static_cast<int>(x.size()) != n)
        return std::nullopt;
    double df = (fqHz[n - 1] - fqHz[0]) / (n - 1);
    if (!(df > 0))
        return std::nullopt;

    // Bin of the first frequency: harmonic grid (f0 = k0 * df) or legacy grid starting near 0
    // (AntScope2: first point at 0.1 MHz treated as DC).
    int k0 = jround(fqHz[0] / df);
    if (std::abs(fqHz[0] - k0 * df) > 0.1 * df)
        k0 = 0;

    int last = k0 + n - 1;                       // highest bin with data
    int fft = 1;
    while (fft / 2 <= last)
        fft <<= 1;
    fft *= 8;                                    // zero padding: smoother curve (not better resolution)

    std::vector<double> re(fft, 0.0), im(fft, 0.0);
    double scale = static_cast<double>(fft) / n / 2.0 / 0.53836;
    for (int i = 0; i < n; i++) {
        double R = r[i], X = x[i];
        double d = (R + Z0_DEVICE) * (R + Z0_DEVICE) + X * X;
        double gRe = (R * R - Z0_DEVICE * Z0_DEVICE + X * X) / d;
        double gIm = (2 * Z0_DEVICE * X) / d;
        // Hamming, half. 0.46146 (not 0.46164) as in the reference: the golden files depend on it.
        double w = 0.53836 - 0.46146 * std::cos(PI + PI * (k0 + i) / last);
        re[k0 + i] = gRe * scale * w;
        im[k0 + i] = gIm * scale * w;
    }
    // DC (not measured): extrapolated from the two lowest bins - magnitude linearly, phase
    // linearly. The sign of the first bin's real part alone (old AntScope2 way) is wrong whenever
    // the reflection has turned the phase of that bin by more than 90 degrees.
    // Linear phase extrapolation p0 = p1 - (p2 - p1) is exact modulo 2*pi for a delay.
    int b = (k0 == 0) ? 1 : k0;
    double m1 = std::hypot(re[b], im[b]);
    double m2 = std::hypot(re[b + 1], im[b + 1]);
    double p1 = std::atan2(im[b], re[b]);
    double p2 = std::atan2(im[b + 1], re[b + 1]);
    double dp = wrap(p2 - p1);
    double p0 = wrap(p1 - b * dp);                       // phase at f = 0
    double mag = std::max(0.0, m1 + b * (m1 - m2));      // magnitude at f = 0
    if (k0 == 0)
        mag = std::max(0.0, 2 * m1 - m2);
    re[0] = std::abs(p0) < PI / 2 ? mag : -mag;
    if (low && low->fHz > 0 && low->fHz < fqHz[0] && k0 > 0) {
        // D3: one point at the device minimum (100 kHz), its phase turned back by the delay of
        // the strongest reflection, found in a first pass with the extrapolated DC.
        double R = low->r, X = low->x;
        double d = (R + Z0_DEVICE) * (R + Z0_DEVICE) + X * X;
        double gRe = (R * R - Z0_DEVICE * Z0_DEVICE + X * X) / d;
        double gIm = (2 * Z0_DEVICE * X) / d;
        // first pass: delay of the strongest reflection with the extrapolated DC
        std::vector<double> tr = re, ti = im;
        for (int k = 1; k < k0; k++) {
            tr[k] = tr[0];
            ti[k] = 0;
        }
        for (int i = 1; i < fft / 2; i++) {
            tr[fft - i] = tr[i];
            ti[fft - i] = -ti[i];
        }
        tr[fft / 2] = 0;
        ti[fft / 2] = 0;
        ifft(tr, ti);
        int pk = 0;
        for (int i = 1; i < fft - fft / 16; i++)       // the record is 0..range; its end holds negative times
            if (std::abs(tr[i]) > std::abs(tr[pk]))
                pk = i;
        double tau = static_cast<double>(pk) / fft / df; // round-trip delay, s (sample = 1 / (fft * df))
        double rot = 2 * PI * low->fHz * tau;            // Gamma(f) ~ Gamma(0) * exp(-j 2 pi f tau)
        double g0 = gRe * std::cos(rot) - gIm * std::sin(rot);
        re[0] = std::max(-1.0, std::min(1.0, g0)) * scale;
    }
    im[0] = 0;
    double dcGamma = re[0] / scale;
    for (int k = 1; k < k0; k++) {                       // bins below the first measured frequency
        re[k] = re[0];
        im[k] = 0;
    }
    // Hermitian mirror -> real time signal
    for (int i = 1; i < fft / 2; i++) {
        re[fft - i] = re[i];
        im[fft - i] = -im[i];
    }
    re[fft / 2] = 0;
    im[fft / 2] = 0;

    ifft(re, im);

    // D4: after the window the impulse of a reflection at 0 m is symmetric, its left half is at
    // the end of the record (negative times). Start the step K samples (~4 resolution cells)
    // before 0 m, otherwise a mismatch right at the connector shows only half of its size.
    int cell = (fft + last - 1) / last;                  // samples per resolution cell (~ fft / last)
    int K = std::min(fft / 8, 4 * cell);

    Result res;
    res.preSamples = K;
    res.length = fft - K;                                // the last K samples belong to negative times
    res.impulse.assign(fft, 0.0);
    res.step.assign(fft, 0.0);
    res.z.assign(fft, 0.0);
    // D2: the step is the sum of the impulse with the same factor as the spectrum (scale), so
    // that the settled level equals the reflection at 0 Hz: s(inf) = Gamma(0).
    double norm = scale;
    double acc = 0;
    for (int i = fft - K; i < fft; i++)
        acc += re[i] / norm;
    for (int i = 0; i < fft; i++) {
        res.impulse[i] = re[i];
        acc += re[i] / norm;
        res.step[i] = acc;
        // D1: Gamma is measured against the analyzer (50 Ohm), so |Z| must use 50 Ohm too.
        double zz = acc >= 1 ? Z_MAX : Z0_DEVICE * (1 + acc) / (1 - acc);
        res.z[i] = (zz < 0 || std::isnan(zz)) ? 0 : std::min(zz, Z_MAX);
    }
    res.rangeM = C * vf / (2.0 * df);
    res.dcGamma = dcGamma;
    res.stepM = res.rangeM / fft;
    res.resonanceDipDb = resonanceDipDb(fqHz, r, x);
    return res;
}

// ---------------------------------------------------------------- RESONANCE

double TdrCalculator::resonanceDipDb(const std::vector<double> &fqHz, const std::vector<double> &r,
                                     const std::vector<double> &x)
{
    int n = 0;
    for (double f : fqHz)
        if (f >= RESONANCE_MIN_HZ && f <= RESONANCE_MAX_HZ)
            n++;
    if (n < 8)
        return 0;
    std::vector<double> u(n), v(n), lg(n), w(n);
    for (size_t i = 0, k = 0; i < fqHz.size(); i++) {
        if (fqHz[i] < RESONANCE_MIN_HZ || fqHz[i] > RESONANCE_MAX_HZ)
            continue;
        double dr = r[i] + Z0_DEVICE, nr = r[i] - Z0_DEVICE, dd = dr * dr + x[i] * x[i];
        double gr = (nr * dr + x[i] * x[i]) / dd, gi = (x[i] * dr - nr * x[i]) / dd;
        u[k] = std::sqrt(fqHz[i] / 1e8);
        v[k] = fqHz[i] / 1e8;
        lg[k] = std::log(std::max(std::hypot(gr, gi), 1e-4));
        w[k] = 1;
        k++;
    }
    double minRes = 0;
    for (int it = 0; it < 6; it++) {
        // weighted least squares for {c0, c1, c2}: normal equations, 3 x 3
        std::array<std::array<double, 4>, 3> a{};
        for (int k = 0; k < n; k++) {
            const double row[3] = {1, u[k], v[k]};
            for (int p = 0; p < 3; p++) {
                for (int q = 0; q < 3; q++)
                    a[p][q] += w[k] * row[p] * row[q];
                a[p][3] += w[k] * row[p] * lg[k];
            }
        }
        std::optional<std::array<double, 3>> c = solve3(a);
        if (!c)
            return 0;
        minRes = 0;
        for (int k = 0; k < n; k++) {
            double res = lg[k] - ((*c)[0] + (*c)[1] * u[k] + (*c)[2] * v[k]);
            minRes = std::min(minRes, res);
            w[k] = res < -0.1 ? 0.05 : 1;               // the notch itself must not bend the fit
        }
    }
    return 20 / std::log(10.0) * minRes;
}

// ---------------------------------------------------------------- end

std::optional<TdrCalculator::End> TdrCalculator::findEnd(const Result &res, double skipM, double maxM,
                                                         double minGamma)
{
    int from = std::max(1, jint(std::ceil(skipM / res.stepM)));
    int to = std::min(res.length - 1, jint(maxM / res.stepM));
    int peak = -1;
    double best = 0;
    for (int i = from; i < to; i++) {
        double a = std::abs(res.impulse[i]);
        if (a > best) {
            best = a;
            peak = i;
        }
    }
    if (peak < 0)
        return std::nullopt;
    // levels before and after the edge, a few resolution cells away from the peak
    int w = std::max(4, jint(0.02 * res.length / 8));
    double before = mean(res.step, std::max(0, peak - 4 * w), std::max(1, peak - 2 * w));
    double after = mean(res.step, std::min(res.length - 2, peak + 2 * w), std::min(res.length - 1, peak + 4 * w));
    double gamma = after - before;
    // strongest excursion after the edge: a capacitor/inductor/antenna may swing and come back
    int s0 = std::min(res.length - 1, peak + 2 * w);
    int s1 = std::min(res.length - 1, std::max(peak + 8 * w, peak + jint(0.3 * peak)));
    double ext = 0;
    for (int k = std::max(0, peak - 2 * w); k <= s1; k++)
        if (std::abs(res.step[k] - before) > std::abs(ext))
            ext = res.step[k] - before;
    if (std::abs(gamma) < minGamma && std::abs(ext) < minGamma)
        return std::nullopt;                             // no clear reflection
    double edge = std::abs(gamma) >= minGamma ? gamma : ext;
    double half = before + edge / 2;
    // 50 % crossing around the peak
    int i = std::max(1, peak - 2 * w);
    int lim = std::min(res.length - 1, peak + 2 * w);
    for (; i < lim; i++) {
        double a = res.step[i - 1] - half, c = res.step[i] - half;
        if ((a <= 0 && c > 0) || (a >= 0 && c < 0))
            break;
    }
    double a = res.step[i - 1], c = res.step[i];
    double frac = (c == a) ? 0 : (half - a) / (c - a);
    End e;
    e.distanceM = (i - 1 + frac) * res.stepM;
    e.gamma = gamma;
    e.open = gamma > 0;

    // does the level stay after the edge? Look up to 30 % of the distance further
    // (at least 8 cells), but not beyond the range and not to the first echo at twice the distance.
    double dev = 0;
    for (int k = s0; k <= s1; k++)
        dev = std::max(dev, std::abs(res.step[k] - after));
    bool settled = dev < MAX_SETTLE_DEVIATION
            || (dev < MAX_CREEP_DEVIATION && creepsToDc(res, peak, w, s0, s1, before, after, gamma));
    if (!settled)
        e.termination = Termination::COMPLEX;
    else if (std::abs(res.dcGamma) < MIN_OPEN_SHORT_DC || std::abs(gamma) < MIN_OPEN_SHORT_STEP
             || (res.dcGamma > 0) != (gamma > 0))
        e.termination = Termination::LOAD;
    else if (res.resonanceDipDb < MAX_RESONANCE_DIP_DB)
        e.termination = Termination::COMPLEX;            // RESONANCE: an antenna, not an open / short
    else
        e.termination = gamma > 0 ? Termination::OPEN : Termination::SHORT;
    e.goodForVf = e.termination == Termination::OPEN || e.termination == Termination::SHORT;
    return e;
}

bool TdrCalculator::endBeforeSkip(const Result &res, double skipM, double resolutionM, double z0)
{
    int a = jround(skipM / res.stepM);
    int b = jround((skipM + std::max(resolutionM, res.stepM)) / res.stepM);
    if (a < 0 || b >= res.length || b <= a)
        return false;
    double level = 0;
    for (int i = a; i < b; i++)
        level += res.step[i];
    level /= (b - a);
    double cable = (z0 - Z0_DEVICE) / (z0 + Z0_DEVICE);
    return std::abs(level - cable) >= NEAR_END_LEVEL;
}

// ---------------------------------------------------------------- ECHO

std::optional<TdrCalculator::SourceMatch> TdrCalculator::sourceMatch(
        const std::vector<double> &fqHz, const std::vector<double> &r, const std::vector<double> &x, double vf,
        double z0, const std::optional<LowPoint> &low, const Result &res, const std::optional<End> &end,
        double resolutionM, double skipM)
{
    if (!end || !end->goodForVf)
        return std::nullopt;
    double at = 2 * end->distanceM - res.rangeM;
    if (at < skipM + resolutionM || at > end->distanceM - 2 * resolutionM)
        return std::nullopt;
    double fmax = fqHz[fqHz.size() - 1];
    std::array<Result, 3> b;
    for (int k = 0; k < 3; k++) {
        Sweep d = sourceMatchBasis(fqHz, r, x, low, fmax, k);
        std::optional<Result> bk = compute(fqHz, d.r, d.x, vf, z0, d.low);
        if (!bk)
            return std::nullopt;
        b[k] = std::move(*bk);
    }
    int i0 = std::max(0, jround((at - resolutionM) / res.stepM));
    int i1 = std::min(res.length - 1, jround((at + resolutionM) / res.stepM));
    std::array<std::array<double, 4>, 3> a{};
    for (int i = i0; i <= i1; i++)
        for (int p = 0; p < 3; p++) {
            for (int q = 0; q < 3; q++)
                a[p][q] += b[p].impulse[i] * b[q].impulse[i];
            a[p][3] += b[p].impulse[i] * res.impulse[i];
        }
    std::optional<std::array<double, 3>> c = solve3(a);
    if (!c || std::abs((*c)[0]) > MAX_SOURCE_MATCH || std::hypot((*c)[0] + (*c)[1], (*c)[2]) > MAX_SOURCE_MATCH)
        return std::nullopt;
    return *c;
}

TdrCalculator::Sweep TdrCalculator::removeSourceMatch(const std::vector<double> &fqHz, const std::vector<double> &r,
                                                      const std::vector<double> &x,
                                                      const std::optional<LowPoint> &low, const SourceMatch &c)
{
    const size_t n = r.size();
    double fmax = fqHz[n - 1];
    Sweep s;
    s.r.resize(n);
    s.x.resize(n);
    for (size_t i = 0; i < n; i++) {
        std::array<double, 2> z = removeSourceMatchPoint(r[i], x[i], c, fqHz[i] / fmax);
        s.r[i] = z[0];
        s.x[i] = z[1];
    }
    if (low) {
        std::array<double, 2> z = removeSourceMatchPoint(low->r, low->x, c, low->fHz / fmax);
        s.low = LowPoint{low->fHz, z[0], z[1]};
    }
    return s;
}

bool TdrCalculator::echoRemoved(const Result &before, const Result &after, const std::optional<End> &end,
                                double resolutionM, double skipM)
{
    if (!end || after.length != before.length)
        return false;
    double at = 2 * end->distanceM - before.rangeM;
    double e0 = levelChange(before, at, resolutionM), e1 = levelChange(after, at, resolutionM);
    if (std::abs(e0) < 0.005 || std::abs(e1) > ECHO_LEFT * std::abs(e0))
        return false;
    int a = jround((skipM + resolutionM) / before.stepM);
    int b = jround((at - 2 * resolutionM) / before.stepM);
    int c = jround((at + 2 * resolutionM) / before.stepM);
    int d = jround((end->distanceM - 2 * resolutionM) / before.stepM);
    // before the echo: at most a small constant offset (the connector of an adapter, its loss),
    // no slope (a wrong e11 at low frequencies tilts the whole step); after it: a constant shift
    return shiftOnly(before, after, a, b, ECHO_PRE_TOL, ECHO_PRE_OFFSET)
            && shiftOnly(before, after, c, d, ECHO_POST_TOL, 1);
}

double TdrCalculator::levelChange(const Result &res, double atM, double resolutionM)
{
    int pk = jround(atM / res.stepM);
    int w = std::max(2, jround(1.5 * resolutionM / res.stepM));
    if (pk - 3 * w < 0 || pk + 3 * w > res.length)
        return 0;
    double a = 0, b = 0;
    for (int i = pk + w; i < pk + 3 * w; i++)
        a += res.step[i];
    for (int i = pk - 3 * w; i < pk - w; i++)
        b += res.step[i];
    return (a - b) / (2 * w);
}

// ---------------------------------------------------------------- earlier reflection

std::optional<TdrCalculator::Reflection> TdrCalculator::findFirst(const Result &res, const std::optional<End> &end,
                                                                  double skipM, double resolutionM, double gapM,
                                                                  double minChange)
{
    if (!end)
        return std::nullopt;
    int w = std::max(2, jround(resolutionM / res.stepM));
    int from = std::max(w, jint(std::ceil(skipM / res.stepM)));
    int to = jint((end->distanceM - gapM) / res.stepM);
    for (int i = from; i < to && i + w < res.length; i++) {
        double d = res.step[i + w] - res.step[i - w];
        if (std::abs(d) < minChange)
            continue;
        // the impulse peak of this change
        int k0 = std::max(1, i - w), k1 = std::min(res.length - 2, i + 2 * w);
        int pk = k0;
        for (int k = k0; k <= k1; k++)
            if (std::abs(res.impulse[k]) > std::abs(res.impulse[pk]))
                pk = k;
        double y0 = std::abs(res.impulse[pk - 1]), y1 = std::abs(res.impulse[pk]), y2 = std::abs(res.impulse[pk + 1]);
        double den = y0 - 2 * y1 + y2;
        double off = den == 0 ? 0 : 0.5 * (y0 - y2) / den;
        Reflection r;
        r.distanceM = (pk + std::max(-0.5, std::min(0.5, off))) * res.stepM;
        if (r.distanceM > end->distanceM - gapM)
            return std::nullopt;
        // FIRST_STEP: detect and show the same quantity - the change of the level across the peak
        // (means over 2 cells on each side, a cell away from it). A connector rings +/- (UHF at
        // GHz): the slope test passes, but the level is the same on both sides.
        r.change = mean(res.step, std::min(res.length - 1, pk + w), std::min(res.length, pk + 3 * w))
                 - mean(res.step, std::max(0, pk - 3 * w), std::max(1, pk - w));
        if (std::abs(r.change) < minChange) {
            i = pk + w;                                  // not a reflection: look further
            continue;
        }
        return r;
    }
    return std::nullopt;
}

double TdrCalculator::level(const Result &res, double fromM, double toM)
{
    int a = std::max(0, jround(fromM / res.stepM));
    int b = std::min(res.length - 1, jround(toM / res.stepM));
    return mean(res.step, a, std::max(a + 1, b));
}

double TdrCalculator::velocityFactor(double vfUsed, double knownLengthM, double measuredLengthM)
{
    return vfUsed * knownLengthM / measuredLengthM;
}

// ---------------------------------------------------------------- FFT

void TdrCalculator::ifft(std::vector<double> &re, std::vector<double> &im)
{
    const int n = static_cast<int>(re.size());
    for (int i = 1, j = 0; i < n; i++) {
        int bit = n >> 1;
        for (; (j & bit) != 0; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j) {
            std::swap(re[i], re[j]);
            std::swap(im[i], im[j]);
        }
    }
    for (int len = 2; len <= n; len <<= 1) {
        double ang = 2 * PI / len;                       // +: inverse
        double wr = std::cos(ang), wi = std::sin(ang);
        for (int i = 0; i < n; i += len) {
            double cr = 1, ci = 0;
            for (int k = 0; k < len / 2; k++) {
                int p = i + k, q = i + k + len / 2;
                double tr = re[q] * cr - im[q] * ci;
                double ti = re[q] * ci + im[q] * cr;
                re[q] = re[p] - tr; im[q] = im[p] - ti;
                re[p] += tr; im[p] += ti;
                double ncr = cr * wr - ci * wi;
                ci = cr * wi + ci * wr;
                cr = ncr;
            }
        }
    }
    for (int i = 0; i < n; i++) {
        re[i] /= n;
        im[i] /= n;
    }
}

} // namespace tdr
