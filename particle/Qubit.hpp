  /***********************************************************************************************//**
 *  Qubit — Implementation of the quantum particle class, be it entangled or not.
 *  Extends ns3::Packet, for it to be sent through the channel as a classical packet would do.
 *  Represents a single qubit, and its standalone features (ID, node ID, collapsed...).
 *  The quantum state (and its fidelity) is represented by the saved QuantumState object, shared (std::shared_ptr<>) by all its entangled partners.
 *
 *  @class      Qubit
 *  @author     QNSat - Pol Gálvez Casasus (PGC), pol.galvez.casasus@estudiantat.upc.edu
 *  @date       2026-may-18
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#ifndef __QUBIT_HPP__
#define __QUBIT_HPP__

#include "dss.hpp"
#include "QuantumState.hpp"
#include <ns3/packet.h>
#include <ns3/node.h>
#include <ns3/node-list.h>
#include <ns3/ipv4-address.h>
#include <optional>
#include <memory>
#include <atomic>

// Represents a single quantum particle in the network, integrated as an ns-3 packet
// This particle can be entangled or not. That information (state and partners) is stored in its shared_ptr QuantumState object
class Qubit : public ns3::Packet, public std::enable_shared_from_this<Qubit>
{
public:
    // FACTORY: only way to create a Qubit; ensures the self weak_ptr in its QuantumState is always valid
    // Passing UINT64_MAX as particle_id triggers auto-generation of a unique identifier
    static std::shared_ptr<Qubit> Create(std::uint64_t particle_id,
        uint32_t node_id,
        const std::complex<double>& alpha = {1.0, 0.0},
        const std::complex<double>& beta = {0.0, 0.0},
        double fidelity = 1.0);

    ~Qubit(void) = default;

    // Qubits are never cloned, no two instances share the same identity
    Qubit(const Qubit&) = delete;
    Qubit& operator=(const Qubit&) = delete;
    Qubit(Qubit&&) = delete;
    Qubit& operator=(Qubit&&) = delete;

    // Obtain unique particle identifier
    // Useful to track propagation and quantum links
    std::uint64_t GetParticleId(void) const { return m_particleId; }

    // Get ID of the node the particle is currently sitting in (m_id of Node in ns-3)
    uint32_t GetNodeId(void) const { return m_nodeId; }

    // Update node ID (e.g.: when particle is received in another node)
    void SetNodeId(uint32_t node_id);

    // Get pointer to Node (ns-3) where particle is currently in
    // That way we can access all characteristic variables of the remote node (IP address, SpaceNetDevices...)
    ns3::Ptr<ns3::Node> GetNode(void) const;

    // Get IP address of node where particle is currently in
    // When QuantumLinkTracker logs the remote IP address, it goes to remote particle and uses this function
    ns3::Ipv4Address GetNodeIPAddress(void) const;

    // In case we want to get the state (GetQuantumState), operate on it outside the particle, and set it again (SetQuantumState) with its updated value
    // // // // // // // //
    // Get QuantumState object (n-dimensional tensor + inherent methods) of quantum particle
    std::shared_ptr<QuantumState> GetQuantumState(void) const { return m_quantumState; }

    // Change QuantumState object (e.g. after an operation)
    void SetQuantumState(std::shared_ptr<QuantumState> state);
    // // // // // // // //

    // Returns READ-ONLY fidelity value ("state quality")
    double GetFidelity(void) const { return m_quantumState->GetFidelity(); }

    // Updates state's fidelity (standalone or entangled), modifying it for all particles that share it
    void SetFidelity(const double fidelity, bool forced = true);

    // Get last time any particle variable (in the whole entanglement) was updated (i.e. node, fidelity, state...)
    ns3::Time GetLastUpdateTime(void) const { return m_lastUpdateTime; }

    // Update m_lastUpdateTime
    void Touch(void);

    // Know if particle is collapsed (already observed)
    bool IsCollapsed(void) const { return m_collapsed; }

    // Obtain bit value (if it exists)
    bool GetBitValue(void) const { return m_bitValue.value(); }

    // Particle observation method: collapses state (to 2D basis state), m_collapsed=true and m_bitValue=output, returns observation result
    bool observe(void);

    // Returns pointer to partner qubit, if in an entangled pair - Useful to obtain info about partner's node
    std::shared_ptr<Qubit> GetPartner(void) const;

    // Returns true if Qubit is in an entangled state (of n qubits)
    bool IsEntangled(void) const;

    // Returns true if Qubit is in an entangled state (of 2 qubits)
    bool IsEntangledPair(void) const;

    // Returns true if Qubit is in a maximally entangled pair state (then we have a Bell State)
    bool IsMaximallyEntangled(void) const;

    // Return the Bell pair type of the state, or nullopt if not a maximally entangled pair
    std::optional<QuantumState::BellPairType> GetBellType(void) const;

protected:
    // Set the qubit amplitudes to alpha|0> + beta|1>; normalizes and marks collapsed if a pure basis state
    // Only called on construction, therefore protected
    void SetAmplitudes(const std::complex<double>& alpha, const std::complex<double>& beta);

    // Mark as collapsed = True with bit_value = value
    void MarkObserved(bool value);

private:
    // Constructor is private — use Qubit::Create() to instantiate
    Qubit(std::uint64_t particle_id,
        uint32_t node_id,
        const std::complex<double>& alpha,
        const std::complex<double>& beta,
        double fidelity);

    // Unique particle identifier
    const std::uint64_t m_particleId;

    // ID of ns-3 node where particle is currently sitting in (corresponds to Node::GetId())
    uint32_t m_nodeId;

    // QuantumState which the particle is associated with as a shared pointer (allows entangled particles to share the value)
    std::shared_ptr<QuantumState> m_quantumState;

    // Last update time (simulation time)
    ns3::Time m_lastUpdateTime;

    // Indicates if state has collapse (observation done)
    bool m_collapsed;

    // Result of measurement; empty if not observed
    std::optional<bool> m_bitValue;

    // Unique identifier generator
    static std::atomic<std::uint64_t> s_nextGeneratedId;
};

#endif /* __QUBIT_HPP__ */
