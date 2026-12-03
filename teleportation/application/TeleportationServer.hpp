/***********************************************************************************************//**
 *  TeleportationServer — NS-3 Application that acts as the receiver in a quantum teleportation session.
 *  Listens for incoming TCP connections from a TeleportationClient, receives the two classical
 *  correction bits encoded in a ClassicalMessage, and applies the corresponding Pauli corrections
 *  to the remote half of the entangled pair to reconstruct the teleported qubit state.
 *
 *  @class      TeleportationServer
 *  @author     QNSat - David F. Marín (DFM), david.francisco.marin@estudiantat.upc.edu
 *  @date       2026-jun-05
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#pragma once

#include "ns3/application.h"
#include "ns3/socket.h"
#include "ns3/tcp-socket.h"

#include "../protocol/TeleportationProtocol.hpp"
#include "../memory/QuantumMemory.hpp"
#include "../memory/ClassicalMemory.hpp"
#include "../memory/Bit.hpp"
#include "../../particle/Qubit.hpp"

namespace ns3
{

class TeleportationServer : public Application
{
public:
    TeleportationServer();

    void StartApplication() override;
    void StopApplication() override;

    void CreateSocket();
    void SetupConnection();

    void SetLocalAddress(const Address& address);

    void HandleRead(Ptr<Socket> socket);
    bool HandleConnectionRequest(Ptr<Socket> socket, const Address& from);
    void HandleAccept(Ptr<Socket> socket, const Address& from);

    ClassicalMessage ExtractPacket(Ptr<Packet> packet);

    bool SetQuantumMemory(Ptr<QuantumMemory> memory);
    bool SetClassicalMemory(Ptr<ClassicalMemory> memory);

private:
    void Finalize(uint64_t localQubitId);

    Ptr<Socket> m_socket;
    Ptr<Socket> m_connectionSocket;

    Address m_localAddress;

    Ptr<QuantumMemory> m_quantumMemory;
    Ptr<ClassicalMemory> m_classicalMemory;

    std::shared_ptr<TeleportationProtocol> m_protocol;
    void recordTeleportation(const std::shared_ptr<Qubit>& qubit);
};

}
