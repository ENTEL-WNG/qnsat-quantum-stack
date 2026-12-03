  /***********************************************************************************************//**
 *  Qubit implementation.
 *
 *  @class      Qubit
 *  @author     QNSat - Pol Gálvez Casasus (PGC), pol.galvez.casasus@estudiantat.upc.edu
 *  @date       2026-may-18
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#include "Qubit.hpp"

#include <ns3/ipv4.h>
#include <stdexcept>
#include <limits>

// Global counter for generating unique particle identifiers; starts at 0 since 0 is now a valid ID
std::atomic<std::uint64_t> Qubit::s_nextGeneratedId{0ULL};

// FACTORY: constructs the Qubit, then patches the self weak_ptr into its QuantumState tuple
std::shared_ptr<Qubit> Qubit::Create(std::uint64_t particle_id,
    uint32_t node_id,
    const std::complex<double>& alpha,
    const std::complex<double>& beta,
    double fidelity)
{
    std::shared_ptr<Qubit> qubit(new Qubit(particle_id, node_id, alpha, beta, fidelity));
    qubit->m_quantumState->SetParticleRef(qubit->m_particleId, qubit->weak_from_this()); // Add pointer to itself in QuantumState's particle_list
    return qubit;
}

// Assign or update the node the particle belongs to
void Qubit::SetNodeId(uint32_t node_id)
{
    m_nodeId = node_id;
    Touch();
}

// Return the ns-3 node pointer where the particle currently resides
ns3::Ptr<ns3::Node> Qubit::GetNode(void) const
{
    return ns3::NodeList::GetNode(m_nodeId);
}

// Return the ns-3 Ipv4Address of the node the particle is staying in
ns3::Ipv4Address Qubit::GetNodeIPAddress(void) const
{
    ns3::Ptr<ns3::Node> node = GetNode();
    ns3::Ptr<ns3::Ipv4> ipv4 = node->GetObject<ns3::Ipv4>();
    return ipv4->GetAddress(1, 0).GetLocal();
}

// Assign a new quantum state to the particle; verifies that this qubit's ID is registered in the new state's particle list
void Qubit::SetQuantumState(std::shared_ptr<QuantumState> state)
{
    if (!state)
        throw std::invalid_argument("Qubit requires a quantum state");

    bool found = false;
    for (const auto& [id, ptr] : state->m_stateParticles)
    {
        if (id == m_particleId) { found = true; break; }
    }
    if (!found)
        throw std::invalid_argument("This qubit's ID is not present in the provided QuantumState's particle list");

    m_quantumState = std::move(state);
    Touch();
}

// Update the fidelity value of the state — if one of the entangled particles has a lower value than the inputted one (faster decoherence), the fidelity is update to the minimum one
void Qubit::SetFidelity(const double fidelity, bool forced)
{
    if (fidelity < 0.0 || fidelity > 1.0)
    {
        throw std::invalid_argument("Fidelity must lie in the [0, 1] interval");
    }
    m_quantumState->SetFidelity(fidelity, forced);
    Touch();
}

// Update the last modification timestamp of the particle
void Qubit::Touch(void)
{
    m_lastUpdateTime = ns3::Simulator::Now();
}

// Particle observation method: collapses state (to 2D basis state), m_collapsed=true and m_bitValue=output, returns observation result
bool Qubit::observe()
{
    auto [bit, collapsed_state] = m_quantumState->Measure(m_particleId);
    SetQuantumState(std::make_shared<QuantumState>(std::move(collapsed_state)));
    MarkObserved(bit);
    return bit;
}

// Returns a shared_ptr to the partner qubit in an entangled pair
std::shared_ptr<Qubit> Qubit::GetPartner(void) const
{
    if (!IsEntangledPair())
        throw std::logic_error("GetPartner() requires a 2-qubit entangled state");

    for (const auto& [id, ptr] : m_quantumState->m_stateParticles)
    {
        if (id != m_particleId)
        {
            std::shared_ptr<Qubit> partner = ptr.lock();
            if (!partner) // The lock() null check catches the case where the partner Qubit has already been destroyed despite still being in the list.
                throw std::runtime_error("Partner qubit has been destroyed");
            return partner;
        }
    }
    throw std::runtime_error("Partner not found in QuantumState particle list");
}

// Returns true if Qubit is in an entangled state (of n qubits)
bool Qubit::IsEntangled(void) const
{
    return m_quantumState->GetNumQubits() > 1;
}

// Returns true if Qubit is in an entangled state (of 2 qubits)
bool Qubit::IsEntangledPair(void) const
{
    return m_quantumState->GetNumQubits() == 2;
}

// Returns true if Qubit is in a maximally entangled pair state (-> Bell State)
bool Qubit::IsMaximallyEntangled(void) const
{
    return m_quantumState->GetBellPairType().has_value();
}

// Return the Bell pair type of the state, or nullopt if not a maximally entangled pair
std::optional<QuantumState::BellPairType> Qubit::GetBellType(void) const
{
    return m_quantumState->GetBellPairType();
}

// Set the qubit state to alpha|0> + beta|1>; normalizes, then marks collapsed if it's in a pure basis state
void Qubit::SetAmplitudes(const std::complex<double>& alpha, const std::complex<double>& beta)
{
    QuantumState::ComplexVector state(2); // Constructor Eigen::VectorXcd state(2) allocates a vector with 2 elements
    state(0) = alpha; // Access elements by index and change their amplitude
    state(1) = beta;

    GetQuantumState()->SetState(state);
}

// Mark the particle as observed with a concrete measurement result (false or true)
void Qubit::MarkObserved(bool value)
{
    m_collapsed = true;
    m_bitValue = value;
    Touch();
}

// Private constructor — called only by Qubit::Create; the weak_ptr slot in the QuantumState is patched by Create after shared_ptr ownership is established
Qubit::Qubit(std::uint64_t particle_id,
    uint32_t node_id,
    const std::complex<double>& alpha,
    const std::complex<double>& beta,
    double fidelity)
    : m_particleId(particle_id == std::numeric_limits<std::uint64_t>::max()
                       ? s_nextGeneratedId.fetch_add(1ULL)
                       : particle_id)
    , m_nodeId(node_id)
    , m_lastUpdateTime(ns3::Seconds(0))
    , m_collapsed(false)
    , m_bitValue(std::nullopt)
{
    if (fidelity < 0.0 || fidelity > 1.0)
        throw std::invalid_argument("Fidelity must lie in the [0, 1] interval");

    if (!ns3::NodeList::GetNode(node_id))
        throw std::invalid_argument("Node ID does not exist in the ns-3 NodeList");

    QuantumState::tuple_list particle_list;
    particle_list.emplace_back(m_particleId, std::weak_ptr<Qubit>{});
    m_quantumState = std::make_shared<QuantumState>(std::move(particle_list), fidelity);

    SetAmplitudes(alpha, beta);
}