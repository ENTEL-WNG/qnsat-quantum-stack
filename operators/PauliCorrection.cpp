/***********************************************************************************************//**
 *  PauliCorrection implementation.
 *  @class      PauliCorrection
 *  @author     QNSat - David F. Marín (DFM), david.francisco.marin@estudiantat.upc.edu / Anna C. Gravenhorst (ACG),  anna.caterina.gravenhorst@estudiantat.upc.edu
 *  @date       2026-may-25
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#include "PauliCorrection.hpp"
#include <stdexcept>

PauliCorrection::PauliCorrection(Type type)
    : m_type(type)
{ }

void PauliCorrection::Apply(QuantumState& state, const std::vector<std::uint32_t>& targets) const
{
    if (targets.size() != 1)
    {
        throw std::invalid_argument("Pauli correction targets exactly one qubit");
    }

    switch (m_type)
    {
    case Type::I:
        return;
    case Type::X:
    {
        QuantumState::ComplexMatrix x(2, 2);
        x << 0, 1,
             1, 0;
        ApplyUnitary(state, x, targets);
        return;
    }
    case Type::Z:
    {
        QuantumState::ComplexMatrix z(2, 2);
        z << 1, 0,
             0, -1;
        ApplyUnitary(state, z, targets);
        return;
    }
    case Type::XZ:
    {
        QuantumState::ComplexMatrix xz(2, 2);
        xz << 0, 1,
              -1, 0;
        ApplyUnitary(state, xz, targets);
        return;
    }
    }
}

PauliCorrection::Type PauliCorrection::TeleportationCorrection(
    QuantumState::BellPairType channel,
    bool bit_control,
    bool bit_target)
{
    using PT = PauliCorrection::Type;
    static const PT kTable[4][4] = {
        { PT::I,  PT::X,  PT::Z,  PT::XZ },  /* PHI_PLUS  */
        { PT::Z,  PT::XZ, PT::I,  PT::X  },  /* PHI_MINUS */
        { PT::X,  PT::I,  PT::XZ, PT::Z  },  /* PSI_PLUS  */
        { PT::XZ, PT::Z,  PT::X,  PT::I  },  /* PSI_MINUS */
    };
    const int col = (bit_control ? 2 : 0) | (bit_target ? 1 : 0);
    return kTable[static_cast<int>(channel)][col];
}
