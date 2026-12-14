// Cable TDR (TDR_v2): the sequence of sweeps, as CableTdrActivity (Android 2.52) and
// CableTdrViewController (iOS). See cabletdrsession.h.

#include "cabletdrsession.h"

#include <algorithm>
#include <cmath>

namespace tdr {

TdrCalculator::Plan CableTdrSession::makePlan(const Device &dev, double vf, double lengthM, int intervals,
                                              bool mismatched)
{
    const int maxPoints = std::min(dev.maxPoints, MAX_POINTS);
    const double range = (lengthM <= 0)
            ? TdrCalculator::C * vf / (2.0 * static_cast<double>(std::max<int64_t>(dev.minHz, 100000))) // longest possible
            : std::max(lengthM * (mismatched ? TdrCalculator::MISMATCH_RANGE_FACTOR : RANGE_MARGIN),
                       lengthM + MIN_MARGIN_M);
    return TdrCalculator::plan(range, vf, dev.minHz, dev.maxHz, maxPoints, intervals);
}

CableTdrSession::Analysis CableTdrSession::analyze(const Sweep &s, const std::optional<TdrCalculator::LowPoint> &low,
                                                   double vf, double z0)
{
    auto once = [&](const std::vector<double> &r, const std::vector<double> &x,
                    const std::optional<TdrCalculator::LowPoint> &lp) {
        Analysis a;
        a.vf = vf;
        a.z0 = z0;
        a.res = TdrCalculator::compute(s.f, r, x, vf, z0, lp);
        if (!a.res)
            return a;
        const size_t n = s.f.size();
        const double df = (s.f[n - 1] - s.f[0]) / static_cast<double>(n - 1);
        a.resolutionM = TdrCalculator::C * vf / (2.0 * df * static_cast<double>(n - 1));
        a.skipM = std::max(0.3, 2 * a.resolutionM);
        a.end = TdrCalculator::findEnd(*a.res, a.skipM, a.res->rangeM * 0.95, MIN_GAMMA);
        // a clear reflection before the strongest one (for an antenna: where the cable ends)
        a.first = TdrCalculator::findFirst(*a.res, a.end, a.skipM, 1.5 * a.resolutionM,
                                           std::max(0.5, 3 * a.resolutionM), FIRST_MIN_CHANGE);
        a.nearEnd = TdrCalculator::endBeforeSkip(*a.res, a.skipM, a.resolutionM, z0);
        if (a.nearEnd) {
            // UNKNOWN_SHORT: whatever findEnd() found beyond the skip zone is noise
            a.end.reset();
            a.first.reset();
        }
        return a;
    };

    Analysis a = once(s.r, s.x, low);
    if (!a.res || a.nearEnd)
        return a;
    // ECHO: the echo of an open / short end from the port (2 L - range): remove the source match
    // found from it and calculate once more; keep it only if the echo went away and nothing else moved
    const auto e11 = TdrCalculator::sourceMatch(s.f, s.r, s.x, vf, z0, low, *a.res, a.end, a.resolutionM, a.skipM);
    if (!e11)
        return a;
    const TdrCalculator::Sweep c = TdrCalculator::removeSourceMatch(s.f, s.r, s.x, low, *e11);
    Analysis ac = once(c.r, c.x, c.low);
    if (!ac.res || !TdrCalculator::echoRemoved(*a.res, *ac.res, a.end, a.resolutionM, a.skipM))
        return a;
    ac.sourceMatch = e11;
    return ac;
}

bool CableTdrSession::inputMismatched(const Analysis &a)
{
    if (!a.res || !a.end)
        return false;
    const double from = std::max(0.3, 2 * a.resolutionM), to = 0.5 * a.end->distanceM;
    return to > from && std::abs(TdrCalculator::level(*a.res, from, to)) > TdrCalculator::INPUT_MISMATCH;
}

CableTdrSession::Request CableTdrSession::tdrRequest(const TdrCalculator::Plan &p)
{
    m_plan = p;
    m_request = Request();
    m_request.startHz = p.startHz;
    m_request.stopHz = p.stopHz;
    m_request.intervals = p.intervals;
    m_request.plan = p;
    return m_request;
}

CableTdrSession::Request CableTdrSession::start(const Input &in, const Device &dev)
{
    m_in = in;
    m_in.quality = std::max(0, std::min(2, in.quality));
    m_dev = dev;
    m_sweep = Sweep();
    m_low.reset();
    m_analysis = Analysis();
    m_failedPoints = 0;
    m_foundLengthM = 0;
    // a cable from the list with Z0 other than 50 Ohm (75 Ohm TV cable, 93 Ohm...)
    m_mismatched = std::abs(m_in.z0 - TdrCalculator::Z0_DEVICE) > 2;
    if (m_in.unknownLength) {
        m_state = State::Coarse;
        return tdrRequest(makePlan(m_dev, m_in.vf, -1, COARSE_INTERVALS, m_mismatched));
    }
    m_state = State::Fine;
    return tdrRequest(makePlan(m_dev, m_in.vf, std::max(MIN_LENGTH_M, m_in.lengthM),
                               QUALITY_INTERVALS[m_in.quality], m_mismatched));
}

std::optional<CableTdrSession::Request> CableTdrSession::onSweep(const Sweep &s)
{
    if (m_state == State::LowPoint) {
        // the result is already there; only refine it with the measured 0 Hz value
        if (!s.f.empty() && s.r.size() == s.f.size() && s.x.size() == s.f.size()) {
            m_low = TdrCalculator::LowPoint{s.f[0], s.r[0], s.x[0]};
            m_analysis = analyze(m_sweep, m_low, m_in.vf, m_in.z0);
        }
        return finish();
    }
    if (m_state != State::Coarse && m_state != State::Fine)
        return std::nullopt;

    const int n = static_cast<int>(s.f.size());
    if (n < TdrCalculator::MIN_POINTS || static_cast<int>(s.r.size()) != n || static_cast<int>(s.x.size()) != n) {
        // MIN_POINTS: no result at all - say so instead of leaving "Measuring 8 / 8"
        m_failedPoints = n;
        m_state = State::Failed;
        return std::nullopt;
    }
    m_sweep = s;
    m_low.reset();
    m_analysis = analyze(m_sweep, m_low, m_in.vf, m_in.z0);
    if (!m_analysis.res) {
        m_failedPoints = n;
        m_state = State::Failed;
        return std::nullopt;
    }

    if (m_state == State::Coarse) {
        // UNKNOWN_SHORT: the end is inside the skip zone of the coarse pass (a short cable, 7.7 m
        // cells): the fine pass for that length resolves it
        const double len = m_analysis.nearEnd ? std::max(MIN_LENGTH_M, m_analysis.skipM)
                : m_analysis.end ? std::max(MIN_LENGTH_M, m_analysis.end->distanceM) : -1;
        if (len > 0) {
            if (inputMismatched(m_analysis))
                m_mismatched = true;
            m_state = State::Fine;
            return tdrRequest(makePlan(m_dev, m_in.vf, len, QUALITY_INTERVALS[m_in.quality], m_mismatched));
        }
    } else if (!m_mismatched && m_analysis.end && inputMismatched(m_analysis)
               && m_plan.rangeM < TdrCalculator::MISMATCH_RANGE_FACTOR * m_analysis.end->distanceM * 0.99) {
        // D5: the cable turned out not matched to 50 Ohm (Z0 not chosen from the list): the echo
        // at 2 L has wrapped into the cable. Once more with the longer range.
        m_mismatched = true;
        return tdrRequest(makePlan(m_dev, m_in.vf, std::max(MIN_LENGTH_M, m_analysis.end->distanceM),
                                   QUALITY_INTERVALS[m_in.quality], true));
    }
    return afterResult();
}

std::optional<CableTdrSession::Request> CableTdrSession::afterResult()
{
    // remember the found length: the next sweep can go straight to the fine pass
    if (m_in.unknownLength && m_analysis.end)
        m_foundLengthM = m_analysis.end->distanceM;
    // D3: one point at the device minimum for the 0 Hz value. Asked as two points 2 kHz apart
    // (FQ101000 SW2000 FRX1), not as one frequency with SW0: Stick 230 (firmware 1.14, USB)
    // answers SW0 at 0.011 MHz with values that fit no frequency, while with a span it measures
    // 0.100 MHz correctly. Only the first point (the device minimum) is used.
    if (m_plan.startHz > m_dev.minHz) {
        m_state = State::LowPoint;
        m_request = Request();
        m_request.startHz = m_dev.minHz;
        m_request.stopHz = m_dev.minHz + LOW_POINT_SPAN_HZ;
        m_request.intervals = 1;
        m_request.lowPoint = true;
        return m_request;
    }
    return finish();
}

std::optional<CableTdrSession::Request> CableTdrSession::finish()
{
    // after the 100 kHz point too, so that the length field and the result agree
    // (Android keeps the value from before the point: a difference of a few mm)
    if (m_in.unknownLength && m_analysis.end)
        m_foundLengthM = m_analysis.end->distanceM;
    m_state = State::Done;
    return std::nullopt;
}

void CableTdrSession::abort()
{
    if (m_state == State::LowPoint)
        m_state = State::Done;           // the result without the 100 kHz point stays
    else if (busy())
        m_state = hasResult() ? State::Done : State::Idle;
}

bool CableTdrSession::recompute(double vf, double z0)
{
    if (m_sweep.f.empty())
        return false;
    m_in.vf = vf;
    m_in.z0 = z0;
    m_analysis = analyze(m_sweep, m_low, vf, z0);
    return m_analysis.res.has_value();
}

bool CableTdrSession::load(const Sweep &s, const std::optional<TdrCalculator::LowPoint> &low, double vf, double z0)
{
    if (busy() || s.f.size() < size_t(TdrCalculator::MIN_POINTS))
        return false;
    m_sweep = s;
    m_low = low;
    m_in.vf = vf;
    m_in.z0 = z0;
    m_in.unknownLength = false;
    m_plan = TdrCalculator::Plan();
    m_request = Request();
    m_failedPoints = 0;
    m_foundLengthM = 0;
    m_mismatched = false;
    m_analysis = analyze(m_sweep, m_low, vf, z0);
    m_state = m_analysis.res ? State::Done : State::Idle;
    return m_analysis.res.has_value();
}

} // namespace tdr
