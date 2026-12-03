  /***********************************************************************************************//**
 *  TensorProduct — Tensor product of two QuantumStates.
 *  Free function — not a gate, does not inherit from QuantumOperator.
 *  Used by BellStateMeasurement to build the temporary 3 or 4-qubit combined state.
 *
 *  @class      TensorProduct
 *  @author     QNSat - David F. Marín (DFM), david.francisco.marin@estudiantat.upc.edu / Anna C. Gravenhorst (ACG),  anna.caterina.gravenhorst@estudiantat.upc.edu
 *  @date       2026-may-25
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#ifndef __TENSOR_PRODUCT_HPP__
#define __TENSOR_PRODUCT_HPP__

#include "QuantumState.hpp"
#include <cstdint>
#include <stdexcept>

// Result of a tensor product operation.
// combined - the new QuantumState (stateAB ⊗ stateCD)
// index_b  - position of particle_id_b in the combined state (same as in stateAB)
// index_c  - position of particle_id_c in the combined state (position in stateCD + stateAB.GetNumQubits())
struct TensorProductResult
{
    QuantumState    combined;
    std::uint32_t   index_b;
    std::uint32_t   index_c;
};

// Build the tensor product of two independent QuantumStates.
//
// stateAB - first state  (the entangled pair containing qubit B)
// stateCD - second state (the entangled pair containing qubit C)
// particle_id_b - particle ID of qubit B; must be registered in stateAB
// particle_id_c - particle ID of qubit C; must be registered in stateCD
//
// The combined tuple list is the concatenation of both particle lists (stateAB first),
// so qubit positions in the combined state are deterministic and match the index fields above.
//
// Fidelity of the combined state defaults to 1.0

TensorProductResult TensorProduct(const QuantumState& stateAB,
                                  const QuantumState& stateCD,
                                  std::uint64_t particle_id_b,
                                  std::uint64_t particle_id_c);

#endif /* __TENSOR_PRODUCT_HPP__ */
