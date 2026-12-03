/***********************************************************************************************//**
 *  ClassicalMessage implementation.
 *  @class      ClassicalMessage
 *  @author     QNSat - David F. Marín (DFM), david.francisco.marin@estudiantat.upc.edu
 *  @date       2026-jun-05
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#include "ClassicalMessage.hpp"

namespace ns3
{

ClassicalMessage::ClassicalMessage()
    : m_bit1(false),
      m_bit2(false),
      m_src(-1),
      m_dst(-1),
      m_bellType(QuantumState::BellPairType::PHI_PLUS),
      m_target_qubit_id(0)
{
}

ClassicalMessage::ClassicalMessage(bool b1, bool b2, int src, int dst,
                                   QuantumState::BellPairType bellType,
                                   uint64_t targetQubitId)
    : m_bit1(b1),
      m_bit2(b2),
      m_src(src),
      m_dst(dst),
      m_bellType(bellType),
      m_target_qubit_id(targetQubitId)
{
}

std::vector<uint8_t> ClassicalMessage::Serialize() const
{
    std::vector<uint8_t> data = {
        static_cast<uint8_t>(m_bit1),
        static_cast<uint8_t>(m_bit2),
        static_cast<uint8_t>(m_src),
        static_cast<uint8_t>(m_dst),
        static_cast<uint8_t>(m_bellType)
    };
    /* Append target_qubit_id as 8 little-endian bytes. */
    for (int i = 0; i < 8; ++i)
    {
        data.push_back(static_cast<uint8_t>((m_target_qubit_id >> (i * 8)) & 0xFF));
    }
    return data;
}

void ClassicalMessage::Deserialize(const std::vector<uint8_t>& data)
{
    if (data.size() < 4)
    {
        return;
    }

    m_bit1 = static_cast<bool>(data[0]);
    m_bit2 = static_cast<bool>(data[1]);
    m_src  = static_cast<int>(data[2]);
    m_dst  = static_cast<int>(data[3]);
    m_bellType = (data.size() >= 5)
        ? static_cast<QuantumState::BellPairType>(data[4])
        : QuantumState::BellPairType::PHI_PLUS;
    m_target_qubit_id = 0;
    if (data.size() >= 13)
    {
        for (int i = 0; i < 8; ++i)
        {
            m_target_qubit_id |= static_cast<uint64_t>(data[5 + i]) << (i * 8);
        }
    }
}

bool ClassicalMessage::GetBit1() const { return m_bit1; }
bool ClassicalMessage::GetBit2() const { return m_bit2; }

int ClassicalMessage::GetSource() const { return m_src; }
int ClassicalMessage::GetDestination() const { return m_dst; }
QuantumState::BellPairType ClassicalMessage::GetBellType() const { return m_bellType; }
uint64_t ClassicalMessage::GetTargetQubitId() const { return m_target_qubit_id; }

}