/***********************************************************************************************//**
 *  NoiseModel — journal extension E2: Bell-diagonal (Werner-parameter) bookkeeping of stored pairs.
 *
 *  A two-qubit state is tracked as a Bell-diagonal state relative to its ideal Bell type, i.e. as
 *  the probabilities of a Pauli error {I, X, Z, Y} on one half. A Werner state of fidelity F is
 *  {F, (1-F)/3, (1-F)/3, (1-F)/3}, with Werner parameter w = (4F-1)/3.
 *
 *  Decay models (selected globally, LEGACY by default so pre-journal runs stay bit-identical):
 *   - LEGACY:       original QNSat behaviour, F <- F * exp(-dt/T), min-coupling of the two halves.
 *   - DEPOLARISING: each stored half undergoes a depolarising channel, p <- e*p + (1-e)/4 with
 *                   e = exp(-dt/T). A Werner state stays Werner, w <- w*e, hence
 *                   F(t) = 1/4 + (F0 - 1/4) * exp(-t/T) for one decaying half and
 *                   F(t) = 1/4 + (F0 - 1/4) * exp(-t/T_A - t/T_B) for two (Eq. 1).
 *   - DEPHASING:    each stored half undergoes pure dephasing (I<->Z and X<->Y mixing with weight
 *                   (1-e)/2). F(t) = 1/2 + (F_I0 - F_Z0)/2 * exp(-sum t/T) + ... (exact for
 *                   Bell-diagonal states; does NOT keep a Werner state Werner).
 *
 *  Entanglement swapping of two Bell-diagonal states (after Pauli-frame correction) composes the
 *  error distributions: p_out[k] = sum_{i xor j = k} p_b[i] * p_c[j]. For two Werner states this
 *  reduces to F_out = F_b F_c + (1-F_b)(1-F_c)/3.
 *
 *  Index encoding: I=0, X=1, Z=2, Y=3 (bit 0 = X component, bit 1 = Z component), so the Pauli
 *  product (up to phase) is the bitwise XOR of indices.
 **************************************************************************************************/

#ifndef __QNSAT_NOISE_MODEL_HPP__
#define __QNSAT_NOISE_MODEL_HPP__

#include <array>
#include <cmath>
#include <limits>
#include <string>
#include <stdexcept>

namespace QNoise {

enum class DecayModel { LEGACY, DEPOLARISING, DEPHASING };

using Pauli = std::array<double, 4>;   /* {I, X, Z, Y} error probabilities */

constexpr int I = 0, X = 1, Z = 2, Y = 3;

inline DecayModel& Model() { static DecayModel m = DecayModel::LEGACY; return m; }
inline bool Legacy() { return Model() == DecayModel::LEGACY; }

inline DecayModel Parse(const std::string& s)
{
    if (s == "legacy")                    return DecayModel::LEGACY;
    if (s == "depol" || s == "depolarising") return DecayModel::DEPOLARISING;
    if (s == "dephase" || s == "dephasing")  return DecayModel::DEPHASING;
    throw std::invalid_argument("unknown decay model '" + s + "' (legacy|depol|dephase)");
}

inline Pauli Werner(double F)
{
    const double r = (1.0 - F) / 3.0;
    return {F, r, r, r};
}

/* Memory decay of ONE stored half during dt with coherence time T, under the selected model. */
inline void Decay(Pauli& p, double dt, double T)
{
    if (dt <= 0.0 || T <= 0.0) return;
    const double e = std::exp(-dt / T);
    switch (Model()) {
        case DecayModel::DEPOLARISING:
            for (auto& v : p) v = e * v + (1.0 - e) / 4.0;
            break;
        case DecayModel::DEPHASING: {
            const double a = (1.0 + e) / 2.0, b = (1.0 - e) / 2.0;
            const Pauli q = p;
            p[I] = a * q[I] + b * q[Z];
            p[Z] = a * q[Z] + b * q[I];
            p[X] = a * q[X] + b * q[Y];
            p[Y] = a * q[Y] + b * q[X];
            break;
        }
        case DecayModel::LEGACY:
            break;
    }
}

/* Depolarising channel acting on one half with output fidelity F_ch (used for the optical channel
 * disturbance of the Transducer): Werner parameter e = (4F_ch - 1)/3. */
inline void Depolarise(Pauli& p, double F_ch)
{
    const double e = (4.0 * F_ch - 1.0) / 3.0;
    for (auto& v : p) v = e * v + (1.0 - e) / 4.0;
}

/* Error distribution of the A-D pair after swapping A-B with C-D (Pauli-frame corrected). */
inline Pauli Compose(const Pauli& a, const Pauli& b)
{
    Pauli out{0.0, 0.0, 0.0, 0.0};
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j)
            out[i ^ j] += a[i] * b[j];
    return out;
}

/* Average output fidelity of teleporting a single qubit of fidelity F_in through a pair with
 * error distribution p: the teleportation channel is the Pauli channel p, whose average Bloch
 * shrink factor is (4 p_I - 1)/3. For F_in = 1 this is (2F + 1)/3. */
inline double TeleportFidelity(double F_in, const Pauli& p)
{
    const double w_in  = 2.0 * F_in - 1.0;
    const double w_tel = (4.0 * p[I] - 1.0) / 3.0;
    return 0.5 * (1.0 + w_in * w_tel);
}

/* Time until p[I] drops to `thr` when the pair decays with total rate r = sum_i 1/T_i over the
 * currently stored halves. 0 if already at/below; +inf if the model's asymptote stays above. */
inline double TimeToThreshold(const Pauli& p, double r, double thr)
{
    const double inf = std::numeric_limits<double>::infinity();
    if (p[I] <= thr) return 0.0;
    if (r <= 0.0)    return inf;
    switch (Model()) {
        case DecayModel::DEPOLARISING: {
            if (thr <= 0.25) return inf;
            return std::log((p[I] - 0.25) / (thr - 0.25)) / r;
        }
        case DecayModel::DEPHASING: {
            const double asym = 0.5 * (p[I] + p[Z]);
            const double amp  = 0.5 * (p[I] - p[Z]);
            if (asym >= thr || amp <= 0.0) return inf;
            return std::log(amp / (thr - asym)) / r;
        }
        case DecayModel::LEGACY:
            break;
    }
    return inf;
}

} // namespace QNoise

#endif /* __QNSAT_NOISE_MODEL_HPP__ */
