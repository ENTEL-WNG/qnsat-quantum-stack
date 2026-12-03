/***********************************************************************************************//**
 *  CnotGate implementation.
 *  @class      CnotGate
 *  @author     QNSat - David F. Marín (DFM), david.francisco.marin@estudiantat.upc.edu / Anna C. Gravenhorst (ACG),  anna.caterina.gravenhorst@estudiantat.upc.edu
 *  @date       2026-may-25
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#include "CnotGate.hpp"
#include <stdexcept>

void CnotGate::Apply(QuantumState& state, const std::vector<std::uint32_t>& targets) const
{
    if (targets.size() != 2)
    {
        throw std::invalid_argument("CNOT gate targets exactly two qubits [control, target]");
    }

    // Little endian convention:
    //
    // Local basis enumeration:
    //   local 0 (00): control=0, target=0  ->  control=0, target=0  -> local 0
    //   local 1 (01): control=1, target=0  ->  control=1, target=1  -> local 3
    //   local 2 (10): control=0, target=1  ->  control=0, target=1  -> local 2
    //   local 3 (11): control=1, target=1  ->  control=1, target=0  -> local 1
    //
    // Matrix layout: U[local_out][local_in]
    //
    //          | 0  1  2  3
    //       ---+------------
    //        0 | 1  0  0  0
    //        1 | 0  0  0  1
    //        2 | 0  0  1  0
    //        3 | 0  1  0  0

    QuantumState::ComplexMatrix u(4, 4);
    u << 1, 0, 0, 0,
         0, 0, 0, 1,
         0, 0, 1, 0,
         0, 1, 0, 0;

    ApplyUnitary(state, u, targets);
}
