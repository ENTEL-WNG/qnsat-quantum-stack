 /***********************************************************************************************//**
 *  BellStateMeasurement implementation.
 *
 *  @class      BellStateMeasurement
 *  @author     Anna C. Gravenhorst (ACG),  anna.caterina.gravenhorst@estudiantat.upc.edu
 *  @date       2026-jun-03
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#include "BellStateMeasurement.hpp"
#include "QuantumState.hpp"
#include "TensorProduct.hpp"
#include "CnotGate.hpp"
#include "HadamardGate.hpp"

#include <ns3/log.h>
#include <algorithm>
#include <stdexcept>
#include <unordered_set>

NS_LOG_COMPONENT_DEFINE("BellStateMeasurement");


BSMResult BellStateMeasurement::Perform(std::shared_ptr<Qubit> b, std::shared_ptr<Qubit> c)
{
    // validations
    if (!b || !c)
        throw std::invalid_argument("BSM requires two non-null qubits");

    if (b->GetQuantumState() == c->GetQuantumState())
    {
        NS_LOG_WARN("BSM aborted: input qubits share the same QuantumState");
        throw std::logic_error("BSM does not operate on qubits that already share a QuantumState");
    }

    std::shared_ptr<QuantumState> stateB = b->GetQuantumState();
    std::shared_ptr<QuantumState> stateC = c->GetQuantumState();

    // Detect protocol mode by dimensions
    //   - Swapping:      both inputs are 2-qubit entangled pairs          (2, 2)
    //   - Teleportation: control (b) is a standalone qubit,               (1, 2)
    //                    target  (c) is one half of an entangled pair
    enum class Mode { SWAPPING, TELEPORTATION };
    Mode mode;

    if (stateB->GetNumQubits() == 2 && stateC->GetNumQubits() == 2)
    {
        mode = Mode::SWAPPING;
    }
    else if (stateB->GetNumQubits() == 1 && stateC->GetNumQubits() == 2)
    {
        mode = Mode::TELEPORTATION;
    }
    else
    {
        NS_LOG_WARN("BSM aborted: unsupported qubit dimension combination ("
            << stateB->GetNumQubits() << ", " << stateC->GetNumQubits() << "). "
            << "Supported modes: swapping (2,2) or teleportation (1,2).");
        throw std::logic_error("BSM only supports swapping (2,2) and teleportation (1,2) modes");
    }

    // Capture original particle IDs of each input state
    // Used after the measurements to classify the surviving qubits by their origin.
    std::unordered_set<std::uint64_t> ids_from_b_state;
    for (const auto& [id, weak] : stateB->GetParticleList())
        ids_from_b_state.insert(id);

    std::unordered_set<std::uint64_t> ids_from_c_state;
    for (const auto& [id, weak] : stateC->GetParticleList())
        ids_from_c_state.insert(id);

    // Store original fidelities
    // Gates are unitary and preserve fidelity
    const double f_b = stateB->GetFidelity();
    const double f_c = stateC->GetFidelity();
    /* E2: Bell-diagonal error distributions (meaningful for 2-qubit states only) */
    const QNoise::Pauli p_b = stateB->GetPauli();
    const QNoise::Pauli p_c = stateC->GetPauli();

    // Build the temporary combined state via tensor product
    // state(B) occupies the low bits, state(C) the high bits.
    TensorProductResult tp = TensorProduct(*stateB, *stateC,
                                            b->GetParticleId(),
                                            c->GetParticleId());
    QuantumState&       temp  = tp.combined;
    const std::uint32_t idx_b = tp.index_b;   // control position
    const std::uint32_t idx_c = tp.index_c;   // target  position

    // Apply BSM circuit: CNOT(b to c), then H on b
    CnotGate     cnot;
    HadamardGate hadamard;
    cnot.Apply(temp, {idx_b, idx_c});
    hadamard.Apply(temp, {idx_b});

    // Promote 'temp' to a shared QuantumState that ALL involved qubits will reference.
    // All 3 or 4 qubits (b, c, and survivors) will share new_state until
    // the measurements collapse and reduce it.
    std::shared_ptr<QuantumState> new_state =
        std::make_shared<QuantumState>(std::move(temp));

    // Point all qubits in new_state to new_state itself.
    for (const auto& [id, weak] : new_state->GetParticleList())
    {
        std::shared_ptr<Qubit> locked = weak.lock();
        if (!locked)
            throw std::runtime_error("BSM: a qubit in the combined state has been destroyed");
        locked->SetQuantumState(new_state);
    }

    // Measure b and c via observe().
    // observe() internally calls QuantumState::Measure(), 
    // After both observes, new_state contains only the surviving qubits.
    const bool bit_b = b->observe();
    const bool bit_c = c->observe();

    // Compute and set the output fidelity on the final state (now A-D, or just B in teleportation):
    // Swapping:      F_out = F_b * F_c + (1 - F_b)(1 - F_c) / 3
    // Teleportation: F_out = min(F_b, F_c) TO DECIDE!!      
    
    // LOOK FOR CORRECT FORMULA FOR TELEPORATION ! ! !
    double f_out;
    if (QNoise::Legacy())
    {
        f_out = (mode == Mode::SWAPPING)
            ? f_b * f_c + (1.0 - f_b) * (1.0 - f_c) / 3.0
            : std::min(f_b, f_c);
        new_state->SetFidelity(f_out);
    }
    else if (mode == Mode::SWAPPING)
    {
        /* E2: exact composition of Bell-diagonal states (reduces to the Werner formula above) */
        new_state->SetPauli(QNoise::Compose(p_b, p_c));
        f_out = new_state->GetFidelity();
    }
    else
    {
        /* E2: teleportation of a qubit of fidelity f_b through the pair C (Pauli channel p_c):
         * average output fidelity (1 + (2 f_b - 1)(4 p_I - 1)/3) / 2, = (2F + 1)/3 for f_b = 1. */
        f_out = QNoise::TeleportFidelity(f_b, p_c);
        new_state->SetFidelity(f_out);
    }

    // Classify surviving qubits by origin
    std::vector<std::shared_ptr<Qubit>> from_control_state;
    std::vector<std::shared_ptr<Qubit>> from_target_state;

    for (const auto& [id, weak] : new_state->GetParticleList())
    {
        std::shared_ptr<Qubit> locked = weak.lock();
        if (!locked)
            throw std::runtime_error("BSM: a surviving qubit has been destroyed");

        if (ids_from_b_state.count(id))
            from_control_state.push_back(std::move(locked));
        else if (ids_from_c_state.count(id))
            from_target_state.push_back(std::move(locked));
        else
            throw std::runtime_error("BSM: surviving qubit ID does not match any input state");
    }

    // Return classical bits + survivors
    return BSMResult{
        bit_b,
        bit_c,
        std::move(from_control_state),
        std::move(from_target_state),
        f_out
    };
}