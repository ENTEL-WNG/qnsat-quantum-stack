/***********************************************************************************************//**
 *  ClassicalMessage — value object carrying the two classical bits produced by a Bell-State
 *  Measurement together with source and destination node identifiers.
 *  Serialised over TCP by TeleportationClient and deserialised by TeleportationServer so that
 *  the receiver can apply the correct Pauli corrections to recover the teleported state.
 *
 *  @class      ClassicalMessage
 *  @author     QNSat - David F. Marín (DFM), david.francisco.marin@estudiantat.upc.edu
 *  @date       2026-jun-05
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#pragma once

#include <cstdint>
#include <vector>

#include "../../particle/QuantumState.hpp"

namespace ns3
{

class ClassicalMessage
{
public:
    ClassicalMessage();
    ClassicalMessage(bool b1, bool b2, int src, int dst,
                     QuantumState::BellPairType bellType,
                     uint64_t targetQubitId = 0);

    std::vector<uint8_t> Serialize() const;
    void Deserialize(const std::vector<uint8_t>& data);

    bool GetBit1() const;
    bool GetBit2() const;

    int GetSource() const;
    int GetDestination() const;
    QuantumState::BellPairType GetBellType() const;
    uint64_t GetTargetQubitId() const;

private:
    bool m_bit1;
    bool m_bit2;

    int m_src;
    int m_dst;
    QuantumState::BellPairType m_bellType;
    uint64_t m_target_qubit_id;
};

}