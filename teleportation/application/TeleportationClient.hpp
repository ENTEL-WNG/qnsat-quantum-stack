/***********************************************************************************************//**
 *  TeleportationClient — NS-3 Application that acts as the sender in a quantum teleportation session.
 *  Connects to a TeleportationServer over TCP, performs a Bell-State Measurement on the qubit to
 *  be teleported and its local half of a shared entangled pair, and transmits the two classical
 *  correction bits to the remote node via a ClassicalMessage.
 *
 *  @class      TeleportationClient
 *  @author     QNSat - David F. Marín (DFM), david.francisco.marin@estudiantat.upc.edu
 *  @date       2026-jun-05
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#pragma once

#include "ns3/application.h"
#include "ns3/socket.h"
#include "ns3/tcp-socket.h"

#include "../protocol/TeleportationRequest.hpp"
#include "../protocol/TeleportationProtocol.hpp"
#include "../memory/QuantumMemory.hpp"
#include "../memory/ClassicalMemory.hpp"
#include "../memory/Bit.hpp"
#include "../../particle/Qubit.hpp"

namespace ns3
{

class TeleportationClient : public Application
{
public:
    TeleportationClient();

    void StartApplication() override;
    void StopApplication() override;

    void CreateSocket();
    void SetupConnection();

    void SetPeerAddress(const Address& address);
    void SetLocalAddress(const Address& address);

    void RequestTeleportation(uint64_t qubitId);

    bool ValidateRequest();

    void SendClassicalBits(const ClassicalMessage& msg);
    void HandleRead(Ptr<Socket> socket);

    bool SetQuantumMemory(Ptr<QuantumMemory> memory);
    bool SetClassicalMemory(Ptr<ClassicalMemory> memory);
    bool StoreTeleportationQubit(const std::shared_ptr<Qubit>& qubit);

private:
    Ptr<Socket> m_socket;

    Address m_localAddress;
    Address m_peerAddress;

    TeleportationRequest* m_request;

    Ptr<QuantumMemory> m_quantumMemory;
    Ptr<ClassicalMemory> m_classicalMemory;
    std::shared_ptr<TeleportationProtocol> m_protocol;
    void recordTeleportation(const std::shared_ptr<Qubit>& qubit);
};

}
