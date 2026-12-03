/***********************************************************************************************//**
 *  TeleportationServer implementation.
 *  @class      TeleportationServer
 *  @author     QNSat - David F. Marín (DFM), david.francisco.marin@estudiantat.upc.edu
 *  @date       2026-jun-05
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#include "TeleportationServer.hpp"
#include "ns3/inet-socket-address.h"
#include "ns3/ipv4-address.h"
#include "ns3/tcp-socket-factory.h"
#include "ns3/log.h"
#include "QuantumLinkTracker.hpp"

#include <atomic>

NS_LOG_COMPONENT_DEFINE("TeleportationServer");

namespace ns3
{

static std::atomic<std::uint64_t>& GetNextServerBitId()
{
    static std::atomic<std::uint64_t> id{0ULL};
    return id;
}

TeleportationServer::TeleportationServer()
{
    m_protocol = std::make_shared<TeleportationProtocol>();
}

void TeleportationServer::StartApplication()
{
    if (!m_quantumMemory)
    {
        m_quantumMemory = GetNode()->GetObject<QuantumMemory>();
    }
    if (!m_classicalMemory)
    {
        m_classicalMemory = GetNode()->GetObject<ClassicalMemory>();
    }
    m_protocol->SetQuantumLinkTracker(GetNode()->GetObject<QuantumLinkTracker>());
    CreateSocket();
    SetupConnection();
}

void TeleportationServer::StopApplication()
{
    if (m_socket)
    {
        m_socket->Close();
    }
}

void TeleportationServer::CreateSocket()
{
    if (m_socket)
    {
        return;
    }

    m_socket = Socket::CreateSocket(GetNode(), TcpSocketFactory::GetTypeId());
    if (!m_socket)
    {
        return;
    }

    m_socket->SetAcceptCallback(
        MakeCallback(&TeleportationServer::HandleConnectionRequest, this),
        MakeCallback(&TeleportationServer::HandleAccept, this));
}

void TeleportationServer::SetupConnection()
{
    if (!m_socket)
    {
        CreateSocket();
    }

    if (!m_socket)
    {
        return;
    }

    if (m_localAddress == Address())
    {
        m_localAddress = InetSocketAddress(Ipv4Address::GetAny(), 9000);
    }

    m_socket->Bind(m_localAddress);
    m_socket->Listen();
}

void TeleportationServer::HandleRead(
    Ptr<Socket> socket)
{
    Ptr<Packet> packet = socket->Recv();
    if (!packet)
    {
        return;
    }

    ClassicalMessage msg = ExtractPacket(packet);
    if (m_classicalMemory)
    {
        auto bitId1 = GetNextServerBitId().fetch_add(1, std::memory_order_relaxed);
        auto bitId2 = GetNextServerBitId().fetch_add(1, std::memory_order_relaxed);
        m_classicalMemory->store_bit(std::make_shared<Bit>(bitId1, msg.GetBit1()));
        m_classicalMemory->store_bit(std::make_shared<Bit>(bitId2, msg.GetBit2()));
    }

    uint64_t qB_id = msg.GetTargetQubitId();

    if (!m_quantumMemory)
    {
        NS_LOG_WARN("TeleportationServer: no QuantumMemory on node. Cannot apply correction.");
        return;
    }

    auto localTracker = GetNode()->GetObject<QuantumLinkTracker>();
    if (!localTracker || !localTracker->hasEntry(qB_id))
    {
        NS_LOG_WARN("TeleportationServer: target qubit " << qB_id
                    << " not found in QLT — qubit may have been destroyed during the process.");
        return;
    }

    auto qB = m_quantumMemory->retrieve_state(qB_id);
    if (!qB)
    {
        NS_LOG_WARN("TeleportationServer: target qubit " << qB_id
                    << " destroyed upon removal from QuantumMemory. Teleportation protocol halted.");
        return;
    }

    m_protocol->ApplyPauliCorrection(msg, qB);

    recordTeleportation(qB);

    auto state = qB->GetQuantumState()->GetState();
    NS_LOG_INFO("TeleportationServer: Pauli correction applied to qubit " << qB_id
                << ". Teleported state: [" << state[0] << ", " << state[1] << "].");

    bool stored = m_quantumMemory->store_state(qB);
    if (stored)
    {
        NS_LOG_INFO("TeleportationServer: corrected qubit " << qB_id << " successfully stored in QuantumMemory.");
    }
    else
    {
        NS_LOG_WARN("TeleportationServer: failed to store corrected qubit " << qB_id << " in QuantumMemory.");
    }

    Finalize(qB_id);
}

ClassicalMessage
TeleportationServer::ExtractPacket(
    Ptr<Packet> packet)
{
    return m_protocol->DecodePacket(packet);
}

void TeleportationServer::Finalize(uint64_t localQubitId)
{
    auto localTracker = GetNode()->GetObject<QuantumLinkTracker>();
    if (localTracker && localTracker->hasEntry(localQubitId))
    {
        localTracker->removeEntry(localQubitId);
    }
}

bool TeleportationServer::HandleConnectionRequest(Ptr<Socket> socket, const Address& from)
{
    (void)socket;
    (void)from;
    return true;
}

void TeleportationServer::HandleAccept(Ptr<Socket> socket, const Address& from)
{
    (void)from;
    m_connectionSocket = socket;
    m_connectionSocket->SetRecvCallback(MakeCallback(&TeleportationServer::HandleRead, this));
}

void TeleportationServer::SetLocalAddress(const Address& address)
{
    m_localAddress = address;
}

bool TeleportationServer::SetQuantumMemory(Ptr<QuantumMemory> memory)
{
    if (!memory)
    {
        return false;
    }
    m_quantumMemory = memory;
    return true;
}

bool TeleportationServer::SetClassicalMemory(Ptr<ClassicalMemory> memory)
{
    if (!memory)
    {
        return false;
    }
    m_classicalMemory = memory;
    return true;
}

void TeleportationServer::recordTeleportation(const std::shared_ptr<Qubit>& qubit)
{
    if (!qubit) return;

    auto node = GetNode();
    if (!node) return;

    rapidjson::StringBuffer str_buf;
    rapidjson::Writer<rapidjson::StringBuffer> writer(str_buf);
    writer.StartObject();
    writer.Key("event");
    writer.String("teleportation received");
    writer.Key("fidelity");
    writer.Double(static_cast<double>(qubit->GetFidelity()));
    writer.EndObject();

    std::string agent = std::to_string(node->GetId()) + ".teleportation_server";
    Database::get().storeKeyValue(
        agent,
        std::string("teleportation"),
        std::string(str_buf.GetString())
    );
}

}

