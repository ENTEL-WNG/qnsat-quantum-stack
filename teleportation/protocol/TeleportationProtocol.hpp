/***********************************************************************************************//**
 *  TeleportationProtocol — encapsulates the quantum-teleportation logic shared between client and server.
 *  Provides Bell-State Measurement (BSM) execution, entanglement validation, and NS-3 packet
 *  construction/parsing for the classical correction channel.
 *
 *  @class      TeleportationProtocol
 *  @author     QNSat - David F. Marín (DFM), david.francisco.marin@estudiantat.upc.edu
 *  @date       2026-jun-05
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#pragma once

#include <memory>
#include "ns3/packet.h"
#include "ns3/ptr.h"

#include "ClassicalMessage.hpp"

class Qubit;
class QuantumLinkTracker;

namespace ns3
{

template <typename T>
class Ptr;

class Packet;

class TeleportationProtocol
{
public:
    TeleportationProtocol();

    void SetQuantumLinkTracker(Ptr<QuantumLinkTracker> tracker);

    ClassicalMessage PerformBSM(
        const std::shared_ptr<Qubit>& qubit,
        const std::shared_ptr<Qubit>& localQubit);

    bool ValidateEntanglement(int src, int dst);

    Ptr<Packet> BuildPacket(const ClassicalMessage& msg);

    ClassicalMessage DecodePacket(Ptr<Packet> packet);

    void ApplyPauliCorrection(
        const ClassicalMessage& msg,
        const std::shared_ptr<Qubit>& target);

private:
    Ptr<QuantumLinkTracker> m_localTracker;
};

}