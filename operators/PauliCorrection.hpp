  /***********************************************************************************************//**
 *  PauliCorrection — PauliCorrection gate implementation (for all 4 types). Extension of QuantumOperator.
 *
 *  @class      PauliCorrection
 *  @author     QNSat - David F. Marín (DFM), david.francisco.marin@estudiantat.upc.edu / Anna C. Gravenhorst (ACG),  anna.caterina.gravenhorst@estudiantat.upc.edu
 *  @date       2026-may-25
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#ifndef __PAULI_CORRECTION_HPP__
#define __PAULI_CORRECTION_HPP__

#include "QuantumOperator.hpp"

class PauliCorrection final : public QuantumOperator
{
public:
    enum class Type
    {
        I = 0,
        X,
        Z,
        XZ
    };

    explicit PauliCorrection(Type type = Type::I);

    void Apply(QuantumState& state, const std::vector<std::uint32_t>& targets) const override;

    Type GetType(void) const { return m_type; }

    static Type TeleportationCorrection(
        QuantumState::BellPairType channel,
        bool bit_control,
        bool bit_target);

private:
    Type m_type;
};

#endif

