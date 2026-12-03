  /***********************************************************************************************//**
 *  QuantumState — Implementation of the quantum state class, representing a standalone or entangled state (n-dimensional).
 *  Shared by all entangled partners.
 *  Contains state's tensor, fidelity, entangled particle list, and Bell state type information.
 *
 *  @class      QuantumState
 *  @author     QNSat - Pol Gálvez Casasus (PGC), pol.galvez.casasus@estudiantat.upc.edu
 *  @date       2026-may-18
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#ifndef __QUANTUM_STATE_HPP__
#define __QUANTUM_STATE_HPP__

#include "dss.hpp"
#include <Eigen/Dense>
#include <tuple>
#include <vector>
#include <cstdint>
#include "NoiseModel.hpp"

class Qubit;

// Represents the complete quantum state of a multi-qubit system.
// Allows modelling, manipulating, and measuring quantum states within the simulator.
// IMPORTANT: Qubit positions follow the "Little endian convention" -> the lowest-indexed qubit occupies the least significant bit position
class QuantumState final
{
public:
    // Types for complex state vectors and operator matrices, an alias for the variable type
    using ComplexVector = Eigen::VectorXcd;
    using ComplexMatrix = Eigen::MatrixXcd;
    typedef std::vector< std::tuple< std::uint64_t, std::weak_ptr<Qubit> > > tuple_list;

    // Possible Bell state types; define what kind of Bell pair this state forms (in case it's a maximally entangled pair)
    enum class BellPairType
    {
        PHI_PLUS = 0,
        PHI_MINUS,
        PSI_PLUS,
        PSI_MINUS
    };

    // Initialize a qubit system in the ground state |0...0>, given a particle tuple list and fidelity
    explicit QuantumState(tuple_list particle_list, double fidelity = 1.0);

    // Initialize a qubit system with a specific state vector (normalized before storing), given a particle tuple list and fidelity
    QuantumState(tuple_list particle_list, const ComplexVector& state, double fidelity = 1.0);

    ~QuantumState(void) = default;
    QuantumState(const QuantumState&) = default;
    QuantumState& operator=(const QuantumState&) = default;
    QuantumState(QuantumState&&) = default;
    QuantumState& operator=(QuantumState&&) = default;

    /* Phase 1 (M5.4 leak check): number of QuantumState objects alive right now */
    static std::int64_t Live(void) { return LiveCounter::Count(); }

    // Return the number of qubits in the system
    std::uint32_t GetNumQubits(void) const { return m_numQubits; }

    // Return the dimension of the state space (2^n)
    std::size_t GetDimension(void) const { return static_cast<std::size_t>(m_state.size()); }

    // Return the current state vector (complex amplitudes of all basis states)
    const ComplexVector& GetState(void) const { return m_state; }

    // Replace the current state with a new one; always normalizes before storing
    void SetState(const ComplexVector& state);

    // Return the particle tuple list
    const tuple_list& GetParticleList(void) const { return m_stateParticles; }

    // Replace the particle list; size must equal the current number of qubits
    void SetParticleList(tuple_list particle_list);

    // Replace both the state vector and particle list together, updating num_qubits accordingly.
    // The state dimension must equal 2^(particle_list.size())
    void SetStateAndParticleList(const ComplexVector& state, tuple_list particle_list);

    // Get the fidelity of the state
    double GetFidelity(void) const { return m_fidelity; }

    /* Sets the state fidelity. forced=true (default): assigns fidelity directly.
     * forced=false: peeks decayed fidelity of all entangled partners from their QuantumMemory
     * and stores the minimum across all partners and the supplied value. */
    void SetFidelity(const double fidelity, bool forced = true);

    /* ---- E2 (journal): Bell-diagonal bookkeeping, used only when QNoise::Model() != LEGACY ---- */

    /* Pauli-error distribution {I, X, Z, Y} of the pair relative to its ideal Bell type.
     * Kept consistent with m_fidelity (= p[I]); a plain SetFidelity(f) resets it to Werner(f). */
    const QNoise::Pauli& GetPauli(void) const { return m_pauli; }
    void SetPauli(const QNoise::Pauli& p) { m_pauli = p; m_fidelity = p[QNoise::I]; }

    /* Apply the memory decay accumulated by every half currently stored in a QuantumMemory since
     * its last update (each with its own memory's coherence time), then Touch those halves.
     * Halves not in a memory (in flight, or just retrieved) do not decay. */
    void ApplyPendingDecay(void);

    /* Same as ApplyPendingDecay but without mutating anything: the Pauli vector "as of now". */
    QNoise::Pauli PeekDecayedPauli(void) const;

    /* Total decay rate sum_i 1/T_i over the halves currently stored in a QuantumMemory. */
    double StoredDecayRate(void) const;

    // Rescale the state vector to unit norm (physically valid state)
    void Normalize(void);

    // Compute the probability of measuring outcome (0 or 1) on a particle without collapsing the state
    double ProbabilityOfOutcome(std::uint64_t particle_id, std::uint8_t outcome) const;

    // Simulate a quantum measurement on a particle; always collapses and reduces the state dimension
    // Returns the classical bit outcome and a new 1-qubit QuantumState representing the measured particle's collapsed basis state (fidelity = 1)
    std::pair<bool, QuantumState> Measure(std::uint64_t particle_id);

    // Extracts the subspace of the remaining qubits after a measurement, repacks indices, and removes the measured particle from the tuple list
    void ReduceAfterMeasurement(std::uint64_t particle_id, std::uint8_t outcome);
    // Return the Bell pair type, or nullopt if the state is not a maximally entangled pair
    std::optional<BellPairType> GetBellPairType(void) const { return m_bellPairType; }

private:
    friend class Qubit;

    /* Counts live objects; copy/move construct as a new object, assignment leaves the count alone */
    struct LiveCounter {
        static std::int64_t& Count(void) { static std::int64_t n = 0; return n; }
        LiveCounter(void) { ++Count(); }
        LiveCounter(const LiveCounter&) { ++Count(); }
        LiveCounter(LiveCounter&&) noexcept { ++Count(); }
        LiveCounter& operator=(const LiveCounter&) { return *this; }
        LiveCounter& operator=(LiveCounter&&) noexcept { return *this; }
        ~LiveCounter(void) { --Count(); }
    };
    LiveCounter m_live;

    // Update the weak_ptr for a particle already registered in the tuple list (called by Qubit::Create after shared_ptr is set up)
    void SetParticleRef(std::uint64_t id, std::weak_ptr<Qubit> ref);

    // Return the qubit index (position in m_stateParticles) for a given particle_id; throws if not found
    std::uint32_t IndexOf(std::uint64_t particle_id) const;

    // Auto-detect and update m_bellPairType from the current state; sets nullopt if not a 2-qubit Bell state
    // Called after any operation that changes m_state (constructors, SetState, Measure)
    void UpdateBellPairType(void);

    // Number of qubits in the system
    std::uint32_t m_numQubits;

    // Tuple vector with entangled particles' IDs and pointers to them
    tuple_list m_stateParticles;

    // State vector (complex amplitudes over all computational basis states)
    ComplexVector m_state;

    /// Fidelity of the state (m_state represent the ideal state, the fidelity marks its "quality")
    double m_fidelity;

    QNoise::Pauli m_pauli;

    // Bell state type (optional — only if it's a maximally entangled pair)
    std::optional<BellPairType> m_bellPairType;

    // Build the bitmask for the bit position of a given qubit index
    // Little endian convention!
    static std::uint64_t OutcomeMask(std::uint32_t qubit_index)
    {
        return (1ULL << qubit_index);
    }

    // Return the total number of computational basis states (-> 2^n)
    static std::uint64_t BasisStateCount(std::uint32_t num_qubits)
    {
        return (1ULL << num_qubits);
    }
};


#endif /* __QUANTUM_STATE_HPP__ */
