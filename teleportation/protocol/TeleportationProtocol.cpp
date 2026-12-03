/***********************************************************************************************//**
 *  TeleportationProtocol implementation.
 *  @class      TeleportationProtocol
 *  @author     QNSat - David F. Marín (DFM), david.francisco.marin@estudiantat.upc.edu
 *  @date       2026-jun-05
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#include "TeleportationProtocol.hpp"

#include "ns3/packet.h"
#include "ns3/ptr.h"
#include "../../particle/Qubit.hpp"
#include "../../BellStateMeasurement.hpp"
#include "../../operators/PauliCorrection.hpp"
#include "../../QuantumLinkTracker.hpp"

namespace ns3
{


TeleportationProtocol::TeleportationProtocol()
    : m_localTracker(nullptr)
{
}

void TeleportationProtocol::SetQuantumLinkTracker(ns3::Ptr<QuantumLinkTracker> tracker)
{
    m_localTracker = tracker;
}

ClassicalMessage TeleportationProtocol::PerformBSM(
    const std::shared_ptr<::Qubit>& qubit,
    const std::shared_ptr<::Qubit>& localQubit)
{
    bool bit1 = false;
    bool bit2 = false;
    int src = -1;
    int dst = -1;
    QuantumState::BellPairType bellType = QuantumState::BellPairType::PHI_PLUS;

    if (!qubit || !localQubit)
    {
        return ClassicalMessage(bit1, bit2, src, dst, bellType);
    }

    src = static_cast<int>(qubit->GetNodeId());
    dst = static_cast<int>(localQubit->GetNodeId());

    std::shared_ptr<::Qubit> remoteQubit;
    try
    {
        remoteQubit = localQubit->GetPartner();
    }
    catch (...)
    {
        remoteQubit = nullptr;
    }

    if (remoteQubit)
    {
        dst = static_cast<int>(remoteQubit->GetNodeId());

        uint64_t localId = localQubit->GetParticleId();
        if (m_localTracker && m_localTracker->hasEntry(localId))
        {
            bellType = m_localTracker->getEntry(localId).m_bellType;
            m_localTracker->removeEntry(localId);
        }
        else if (localQubit->GetBellType().has_value())
        {
            bellType = localQubit->GetBellType().value();
        }

        try
        {
            auto result = BellStateMeasurement::Perform(qubit, localQubit);
            bit1 = result.bit_control;
            bit2 = result.bit_target;
        }
        catch (...)
        {
            bit1 = qubit->observe();
            bit2 = localQubit->observe();
        }
    }
    else
    {
        bit1 = qubit->observe();
        bit2 = localQubit->observe();
    }

    return ClassicalMessage(bit1, bit2, src, dst, bellType);
}

bool TeleportationProtocol::ValidateEntanglement(int src, int dst)
{
    (void)src;
    (void)dst;
    return true;
}

Ptr<Packet> TeleportationProtocol::BuildPacket(const ClassicalMessage& msg)
{
    auto serialized = msg.Serialize();
    uint8_t* buffer = serialized.data();
    return Create<Packet>(buffer, serialized.size());
}

ClassicalMessage TeleportationProtocol::DecodePacket(Ptr<Packet> packet)
{
    uint32_t size = packet->GetSize();
    std::vector<uint8_t> buffer(size);
    packet->CopyData(buffer.data(), size);

    ClassicalMessage msg;
    msg.Deserialize(buffer);
    return msg;
}

void TeleportationProtocol::ApplyPauliCorrection(
    const ClassicalMessage& msg,
    const std::shared_ptr<::Qubit>& target)
{
    if (!target)
    {
        return;
    }

    auto targetState = target->GetQuantumState();
    if (!targetState)
    {
        return;
    }

    auto type = PauliCorrection::TeleportationCorrection(
        msg.GetBellType(), msg.GetBit1(), msg.GetBit2());
    PauliCorrection correction(type);
    correction.Apply(*targetState, {0});
}

}