/***********************************************************************************************//**
 *  HadamardGate implementation.
 *  @class      HadamardGate
 *  @author     QNSat - David F. Marín (DFM), david.francisco.marin@estudiantat.upc.edu / Anna C. Gravenhorst (ACG),  anna.caterina.gravenhorst@estudiantat.upc.edu
 *  @date       2026-may-25
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#include "HadamardGate.hpp"
#include <cmath>
#include <stdexcept>
 
void HadamardGate::Apply(QuantumState& state, const std::vector<std::uint32_t>& targets) const
{
    if (targets.size() != 1)
    {
        throw std::invalid_argument("Hadamard gate targets exactly one qubit");
    }
 
// Single-qubit gate: little endian convention has no effect here (only one bit).
// local 0: qubit=0  ->  1/√2|0⟩ + 1/√2|1⟩
// local 1: qubit=1  ->  1/√2|0⟩ - 1/√2|1⟩
    const double inv_sqrt2 = 1.0 / std::sqrt(2.0);
    QuantumState::ComplexMatrix h(2, 2);
    h << inv_sqrt2,  inv_sqrt2,
         inv_sqrt2, -inv_sqrt2;
 
    ApplyUnitary(state, h, targets);
}
