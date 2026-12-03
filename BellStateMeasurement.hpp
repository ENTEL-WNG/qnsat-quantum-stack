 /***********************************************************************************************//**
 *  BellStateMeasurement — Used by quantum protocols such as entanglement swapping and teleportation.
 *  Uses: Qubit, QuantumState, TensorProduct, CnotGate, HadamardGate.
 *
 *  Instant action — does not advance ns-3 simulation time.
 *
 *  Convention for protocol modes (detected automatically from input dimensions):
 *    - Swapping:      both inputs are in 2-qubit entangled pairs
 *    - Teleportation: control (b) is the standalone qubit to teleport (1-qubit state),
 *                     target (c) is one half of the shared entangled pair (2-qubit state)
 *
 *  @class      BellStateMeasurement
 *  @author     Anna C. Gravenhorst (ACG),  anna.caterina.gravenhorst@estudiantat.upc.edu
 *  @date       2026-jun-03
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#ifndef __BELL_STATE_MEASUREMENT_HPP__
#define __BELL_STATE_MEASUREMENT_HPP__

#include "Qubit.hpp"
#include <memory>
#include <vector>
#include <cstdint>

// Result of a Bell State Measurement.
//   bit_control         — classical result of measuring the control qubit (b)
//   bit_target          — classical result of measuring the target qubit  (c)
//   from_control_state  — surviving qubits that came from b's original state
//   from_target_state   — surviving qubits that came from c's original state
//
// For swapping:
//   from_control_state = [A]   from_target_state = [D]   (A and D now entangled)
//
// For teleportation (b = M as control, c = A as target):
//   from_control_state = []    from_target_state = [B]   (B carries the teleported state, awaits Pauli correction)

// Note for teleportation: the surviving qubit in from_target_state requires Pauli corrections based on (bit_control, bit_target)
// before it is usable. Applying those corrections is the caller's responsibility.
struct BSMResult
{
    bool                                  bit_control;
    bool                                  bit_target;
    std::vector<std::shared_ptr<Qubit>>   from_control_state;
    std::vector<std::shared_ptr<Qubit>>   from_target_state;
    double                                fidelity;  
};

class BellStateMeasurement
{
public:
    // Perform a Bell State Measurement on qubits b (control) and c (target).
    //
    // Returns: the two classical bits and shared_ptrs to all surviving qubits,
    // classified by which original state they came from.
    static BSMResult Perform(std::shared_ptr<Qubit> b, std::shared_ptr<Qubit> c);
};

#endif /* __BELL_STATE_MEASUREMENT_HPP__ */