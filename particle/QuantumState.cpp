  /***********************************************************************************************//**
 *  QuantumState implementation.
 *
 *  @class      QuantumState
 *  @author     QNSat - Pol Gálvez Casasus (PGC), pol.galvez.casasus@estudiantat.upc.edu
 *  @date       2026-may-18
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#include "QuantumState.hpp"
#include "Qubit.hpp"
#include "QuantumMemory.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <ns3/random-variable-stream.h>
#include <ns3/log.h>
#include <ns3/simulator.h>
#include <ns3/node.h>
NS_LOG_COMPONENT_DEFINE("QuantumState");


// Initialize a quantum system in the ground state |0...0> from a particle list and fidelity
QuantumState::QuantumState(tuple_list particle_list, double fidelity)
    : m_numQubits(static_cast<std::uint32_t>(particle_list.size()))
    , m_stateParticles(std::move(particle_list))
    , m_state(ComplexVector::Zero(BasisStateCount(m_numQubits)))
    , m_fidelity(fidelity)
    , m_pauli(QNoise::Werner(fidelity))
{
    if (m_numQubits == 0)
        throw std::invalid_argument("QuantumState requires at least one qubit");

    std::vector<std::uint64_t> ids;
    ids.reserve(m_stateParticles.size());
    for (const auto& [id, ptr] : m_stateParticles)
        ids.push_back(id);
    std::sort(ids.begin(), ids.end());
    if (std::adjacent_find(ids.begin(), ids.end()) != ids.end())
        throw std::invalid_argument("QuantumState particle list contains duplicate IDs");

    m_state(0) = ComplexVector::Scalar(1.0, 0.0); // |0...0> ground state
}

// Constructor with an explicit state vector; derives dimension from the particle list and normalizes before storing
QuantumState::QuantumState(tuple_list particle_list, const ComplexVector& state, double fidelity)
    : m_numQubits(static_cast<std::uint32_t>(particle_list.size()))
    , m_stateParticles(std::move(particle_list))
    , m_state(state)
    , m_fidelity(fidelity)
    , m_pauli(QNoise::Werner(fidelity))
{
    if (m_numQubits == 0)
        throw std::invalid_argument("QuantumState requires at least one qubit");

    std::vector<std::uint64_t> ids;
    ids.reserve(m_stateParticles.size());
    for (const auto& [id, ptr] : m_stateParticles)
        ids.push_back(id);
    std::sort(ids.begin(), ids.end());
    if (std::adjacent_find(ids.begin(), ids.end()) != ids.end())
        throw std::invalid_argument("QuantumState particle list contains duplicate IDs");

    if (m_state.size() != static_cast<Eigen::Index>(BasisStateCount(m_numQubits)))
        throw std::invalid_argument("QuantumState dimension does not match qubit count");

    Normalize();
    UpdateBellPairType();
}

// Replace the current state with a new one; always normalizes before storing
void QuantumState::SetState(const ComplexVector& state)
{
    if (state.size() != static_cast<Eigen::Index>(BasisStateCount(m_numQubits)))
    {
        throw std::invalid_argument("QuantumState dimension does not match qubit count");
    }
    m_state = state;
    Normalize();
    UpdateBellPairType();
}

// Replace the particle list; the new list must contain exactly m_numQubits entries with unique IDs
void QuantumState::SetParticleList(tuple_list particle_list)
{
    if (particle_list.size() != static_cast<std::size_t>(m_numQubits))
        throw std::invalid_argument("SetParticleList: particle count does not match number of qubits");

    std::vector<std::uint64_t> ids;
    ids.reserve(particle_list.size());
    for (const auto& [id, ptr] : particle_list)
        ids.push_back(id);
    std::sort(ids.begin(), ids.end());
    if (std::adjacent_find(ids.begin(), ids.end()) != ids.end())
        throw std::invalid_argument("SetParticleList: particle list contains duplicate IDs");

    m_stateParticles = std::move(particle_list);
}

// Replace the state vector and particle list together, updating num_qubits accordingly
// state.size() must equal 2^(particle_list.size())
void QuantumState::SetStateAndParticleList(const ComplexVector& state, tuple_list particle_list)
{
    const auto n = static_cast<std::uint32_t>(particle_list.size());
    if (n == 0)
        throw std::invalid_argument("SetStateAndParticleList: particle list must not be empty");

    if (state.size() != static_cast<Eigen::Index>(BasisStateCount(n)))
        throw std::invalid_argument("SetStateAndParticleList: state dimension does not match 2^n qubits");

    std::vector<std::uint64_t> ids;
    ids.reserve(particle_list.size());
    for (const auto& [id, ptr] : particle_list)
        ids.push_back(id);
    std::sort(ids.begin(), ids.end());
    if (std::adjacent_find(ids.begin(), ids.end()) != ids.end())
        throw std::invalid_argument("SetStateAndParticleList: particle list contains duplicate IDs");

    m_numQubits = n;
    m_stateParticles = std::move(particle_list);
    m_state = state;
    Normalize();
    UpdateBellPairType();
}

/* Sets updated fidelity to state.
 * forced=true:  assigns fidelity directly.
 * forced=false: peeks the current decayed fidelity of every entangled partner from
 *               its node's QuantumMemory and sets m_fidelity to the minimum across
 *               all partners and the supplied value. */
void QuantumState::SetFidelity(const double fidelity, bool forced)
{
    if (forced)
    {
        m_fidelity = fidelity;
        m_pauli    = QNoise::Werner(fidelity);
        return;
    }

    double min_fidelity = fidelity;

    for (const auto& [id, weak_ptr] : m_stateParticles)
    {
        auto partner = weak_ptr.lock();
        if (!partner) continue;

        ns3::Ptr<ns3::Node> node = partner->GetNode();
        if (!node) continue;

        ns3::Ptr<QuantumMemory> mem = node->GetObject<QuantumMemory>();
        if (!mem) continue;

        double peeked = mem->peek_particle_fidelity(id);
        if (peeked < min_fidelity)
            min_fidelity = peeked;

        partner->Touch();
    }

    m_fidelity = min_fidelity;
}

/* E2: visit every half of this state that is currently stored in its node's QuantumMemory. */
template <typename F>
static void ForEachStoredHalf(const QuantumState::tuple_list& particles, F&& fn)
{
    for (const auto& [id, weak_ptr] : particles)
    {
        auto q = weak_ptr.lock();
        if (!q) continue;
        ns3::Ptr<ns3::Node> node = q->GetNode();
        if (!node) continue;
        ns3::Ptr<QuantumMemory> mem = node->GetObject<QuantumMemory>();
        if (!mem || !mem->contains(id)) continue;
        fn(q, mem);
    }
}

void QuantumState::ApplyPendingDecay(void)
{
    const ns3::Time now = ns3::Simulator::Now();
    ForEachStoredHalf(m_stateParticles, [&](const std::shared_ptr<Qubit>& q, ns3::Ptr<QuantumMemory> mem) {
        QNoise::Decay(m_pauli, (now - q->GetLastUpdateTime()).GetSeconds(), mem->GetCoherenceTime());
        q->Touch();
    });
    m_fidelity = m_pauli[QNoise::I];
}

QNoise::Pauli QuantumState::PeekDecayedPauli(void) const
{
    const ns3::Time now = ns3::Simulator::Now();
    QNoise::Pauli p = m_pauli;
    ForEachStoredHalf(m_stateParticles, [&](const std::shared_ptr<Qubit>& q, ns3::Ptr<QuantumMemory> mem) {
        QNoise::Decay(p, (now - q->GetLastUpdateTime()).GetSeconds(), mem->GetCoherenceTime());
    });
    return p;
}

double QuantumState::StoredDecayRate(void) const
{
    double r = 0.0;
    ForEachStoredHalf(m_stateParticles, [&](const std::shared_ptr<Qubit>&, ns3::Ptr<QuantumMemory> mem) {
        r += 1.0 / mem->GetCoherenceTime();
    });
    return r;
}

// Rescale the state vector to unit norm (physically valid state)
void QuantumState::Normalize(void)
{
    const double norm = m_state.norm();
    if (norm == 0.0) // FUTURE: Might need to check in epsilon value, not exactly zero
    {
        throw std::runtime_error("Cannot normalize a null quantum state");
    }
    m_state /= norm;
}

// Return the position (qubit index) of a particle in m_stateParticles by its ID
std::uint32_t QuantumState::IndexOf(std::uint64_t particle_id) const
{
    for (std::uint32_t i = 0; i < static_cast<std::uint32_t>(m_stateParticles.size()); ++i)
    {
        if (std::get<0>(m_stateParticles[i]) == particle_id)
            return i;
    }
    throw std::invalid_argument("Particle ID not found in QuantumState");
}

// Compute the probability of measuring outcome (0 or 1) on a particle without collapsing the state
double QuantumState::ProbabilityOfOutcome(std::uint64_t particle_id, std::uint8_t outcome) const
{
    if (outcome > 1)
        throw std::invalid_argument("Outcome must be 0 or 1");

    const std::uint32_t qubit_index = IndexOf(particle_id);
    double probability = 0.0;
    const std::uint64_t total_dim = BasisStateCount(m_numQubits);
    const std::uint64_t mask = OutcomeMask(qubit_index);

    for (std::uint64_t basis = 0; basis < total_dim; ++basis)
    {
        const bool bit = ((basis & mask) != 0);
        if (static_cast<std::uint8_t>(bit) == outcome)
            probability += std::norm(m_state(static_cast<Eigen::Index>(basis)));
    }
    return probability;
}

// Simulate a quantum measurement on a particle; always collapses the state and reduces its dimension
// Returns the classical bit and a fresh 1-qubit QuantumState for the measured particle in its collapsed basis state (fidelity = 1)
std::pair<bool, QuantumState> QuantumState::Measure(std::uint64_t particle_id)
{
    const double p0 = ProbabilityOfOutcome(particle_id, 0);
    const double p1 = ProbabilityOfOutcome(particle_id, 1);
    const double total = p0 + p1;
    if (total == 0.0)
        throw std::runtime_error("Invalid quantum state: zero measurement probability");

    ns3::Ptr<ns3::UniformRandomVariable> rng = ns3::CreateObject<ns3::UniformRandomVariable>();
    const double r = rng->GetValue(0.0, 1.0);
    const std::uint8_t outcome = (r < p0 / total) ? 0 : 1;

    const std::uint32_t qubit_index = IndexOf(particle_id);
    const std::uint64_t basis_count = BasisStateCount(m_numQubits);
    const std::uint64_t mask = OutcomeMask(qubit_index);
    ComplexVector collapsed = ComplexVector::Zero(basis_count);
    double norm = 0.0;

    for (std::uint64_t basis = 0; basis < basis_count; ++basis)
    {
        const bool bit = ((basis & mask) != 0);
        if (static_cast<std::uint8_t>(bit) == outcome)
        {
            collapsed(static_cast<Eigen::Index>(basis)) = m_state(static_cast<Eigen::Index>(basis));
            norm += std::norm(collapsed(static_cast<Eigen::Index>(basis)));
        }
    }
    if (norm == 0.0)
        throw std::runtime_error("Measurement collapse produced a null state");
    m_state = collapsed / std::sqrt(norm);

    // 1-qubit case: state is already the collapsed basis state — return a copy of itself at fidelity 1
    if (m_numQubits == 1)
    {
        QuantumState result = *this;
        result.m_fidelity = 1.0;
        return {static_cast<bool>(outcome), std::move(result)};
    }

    // Multi-qubit case: capture the weak_ptr before ReduceAfterMeasurement erases the entry
    std::weak_ptr<Qubit> measured_ptr = std::get<1>(m_stateParticles[qubit_index]);

    ReduceAfterMeasurement(particle_id, outcome);

    // Build the collapsed 1-qubit state: |0> or |1> depending on outcome
    ComplexVector basis_state = ComplexVector::Zero(2);
    basis_state(outcome) = 1.0;
    tuple_list measured_list;
    measured_list.emplace_back(particle_id, std::move(measured_ptr));

    return {static_cast<bool>(outcome), QuantumState(std::move(measured_list), basis_state, 1.0)};
}

// Extracts the subspace of the remaining qubits after a single measurement, repacks indices, and removes the particle from the tuple list
void QuantumState::ReduceAfterMeasurement(std::uint64_t particle_id, std::uint8_t outcome)
{
    const std::uint32_t qubit_index = IndexOf(particle_id);

    if (m_numQubits == 1)
        throw std::invalid_argument("Cannot reduce: no qubits would remain after measurement");

    const std::uint64_t mask = OutcomeMask(qubit_index);
    const std::uint64_t expected_bit = outcome ? mask : 0ULL;

    // Collect remaining qubit indices (all except the measured one)
    std::vector<std::uint32_t> remaining;
    for (std::uint32_t q = 0; q < m_numQubits; ++q)
        if (q != qubit_index)
            remaining.push_back(q);

    const std::uint32_t new_num_qubits = static_cast<std::uint32_t>(remaining.size());
    ComplexVector new_state = ComplexVector::Zero(BasisStateCount(new_num_qubits));
    const std::uint64_t total_dim = BasisStateCount(m_numQubits);

    for (std::uint64_t basis = 0; basis < total_dim; ++basis)
    {
        if ((basis & mask) != expected_bit)
            continue;

        std::uint64_t new_basis = 0;
        for (std::size_t i = 0; i < remaining.size(); ++i)
        {
            if (basis & OutcomeMask(remaining[i]))
                new_basis |= (1ULL << i);
        }
        new_state(static_cast<Eigen::Index>(new_basis)) = m_state(static_cast<Eigen::Index>(basis));
    }

    m_stateParticles.erase(m_stateParticles.begin() + qubit_index);
    m_numQubits = new_num_qubits;
    m_state = new_state;
    Normalize();
    UpdateBellPairType();
}

// Auto-detect Bell pair type from the current 2-qubit state vector; sets nullopt otherwise
// ! If it takes a lot of time to compute, we could simply create one inv_sqrt and window it through the state
void QuantumState::UpdateBellPairType(void)
{
    if (m_numQubits != 2)
    {
        m_bellPairType = std::nullopt;
        return;
    }

    const double inv_sqrt2 = 1.0 / std::sqrt(2.0);
    constexpr double eps = 1e-9;

    ComplexVector phi_plus(4),  phi_minus(4), psi_plus(4), psi_minus(4);
    phi_plus  <<  inv_sqrt2, 0.0,        0.0,        inv_sqrt2;
    phi_minus <<  inv_sqrt2, 0.0,        0.0,       -inv_sqrt2;
    psi_plus  <<  0.0,       inv_sqrt2,  inv_sqrt2,  0.0;
    psi_minus <<  0.0,       inv_sqrt2, -inv_sqrt2,  0.0;

    // If dot product Particular bell state x vector state ≈ 1 means the state is that Bell state
    const auto fidelity = [&](const ComplexVector& bell) -> double {
        return std::norm(m_state.dot(bell));
    };

    if (fidelity(phi_plus)  >= 1.0 - eps) { m_bellPairType = BellPairType::PHI_PLUS;  return; }
    if (fidelity(phi_minus) >= 1.0 - eps) { m_bellPairType = BellPairType::PHI_MINUS; return; }
    if (fidelity(psi_plus)  >= 1.0 - eps) { m_bellPairType = BellPairType::PSI_PLUS;  return; }
    if (fidelity(psi_minus) >= 1.0 - eps) { m_bellPairType = BellPairType::PSI_MINUS; return; }

    m_bellPairType = std::nullopt;
}

// Update the weak_ptr for an existing particle entry in the tuple list
void QuantumState::SetParticleRef(std::uint64_t id, std::weak_ptr<Qubit> ref)
{
    for (auto& [particle_id, ptr] : m_stateParticles)
    {
        if (particle_id == id)
        {
            ptr = std::move(ref);
            return;
        }
    }
    throw std::invalid_argument("Particle ID not found in QuantumState particle list");
}