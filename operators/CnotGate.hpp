  /***********************************************************************************************//**
 *  CnotGate — CnotGate gate implementation. Extension of QuantumOperator.
 *
 *  @class      CnotGate
 *  @author     QNSat - David F. Marín (DFM), david.francisco.marin@estudiantat.upc.edu / Anna C. Gravenhorst (ACG),  anna.caterina.gravenhorst@estudiantat.upc.edu
 *  @date       2026-may-25
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#ifndef __CNOT_GATE_HPP__
#define __CNOT_GATE_HPP__

#include "QuantumOperator.hpp"

class CnotGate final : public QuantumOperator
{
public:
    void Apply(QuantumState& state, const std::vector<std::uint32_t>& targets) const override;
};

#endif
