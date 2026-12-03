/***********************************************************************************************//**
 *  TeleportationClient implementation.
 *  @class      TeleportationClient
 *  @author     QNSat - David F. Marín (DFM), david.francisco.marin@estudiantat.upc.edu
 *  @date       2026-jun-05
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#include "TeleportationClient.hpp"
#include "ns3/inet-socket-address.h"
#include "ns3/ipv4-address.h"
#include "ns3/tcp-socket-factory.h"
#include "ns3/log.h"
#include "QuantumLinkTracker.hpp"

#include <atomic>

NS_LOG_COMPONENT_DEFINE("TeleportationClient");

namespace ns3
{

static std::atomic<std::uint64_t>& GetNextClassicalBitId()
{
    static std::atomic<std::uint64_t> id{0ULL};
    return id;
}

TeleportationClient::TeleportationClient()
    : m_request(nullptr)
{
    m_protocol = std::make_shared<TeleportationProtocol>();
}

void TeleportationClient::StartApplication()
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

void TeleportationClient::StopApplication()
{
    if (m_socket)
    {
        m_socket->Close();
    }
}

void TeleportationClient::CreateSocket()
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

    m_socket->SetRecvCallback(MakeCallback(&TeleportationClient::HandleRead, this));
}

void TeleportationClient::SetupConnection()
{
    if (!m_socket)
    {
        CreateSocket();
    }

    if (!m_socket || m_peerAddress == Address())
    {
        return;
    }

    if (m_localAddress != Address())
    {
        m_socket->Bind(m_localAddress);
    }

    m_socket->Connect(m_peerAddress);
}

void TeleportationClient::RequestTeleportation(uint64_t qubitId)
{
    if (!ValidateRequest() || !m_quantumMemory || !m_classicalMemory)
    {
        return;
    }

    auto tracker = GetNode()->GetObject<QuantumLinkTracker>();
    if (!tracker)
    {
        NS_LOG_WARN("TeleportationClient: no QuantumLinkTracker on node. Teleportation aborted.");
        return;
    }

    auto M = m_quantumMemory->retrieve_state(qubitId);
    if (!M)
    {
        NS_LOG_WARN("TeleportationClient: qubit " << qubitId
                    << " destroyed upon removal. Teleportation protocol halted.");
        return;
    }

    Ipv4Address peerIp = InetSocketAddress::ConvertFrom(m_peerAddress).GetIpv4();

    std::shared_ptr<Qubit> qA;
    uint64_t qA_id = 0;
    uint64_t qB_id = 0;

    while (true)
    {
        auto linkOpt = tracker->findNewestByRemoteIp(peerIp);
        if (!linkOpt.has_value())
        {
            NS_LOG_WARN("TeleportationClient: no active quantum links with " << peerIp
                        << ". Teleportation protocol halted.");
            return;
        }

        qA_id = linkOpt->m_local_particle_id;
        qB_id = linkOpt->m_remote_particle_id;

        qA = m_quantumMemory->retrieve_state(qA_id);
        if (!qA)
        {
            NS_LOG_WARN("TeleportationClient: Bell-pair qubit " << qA_id
                        << " destroyed upon removal. Searching for another link with "
                        << peerIp << "...");
            /* Stale QLT entry — evict it so the next findNewestByRemoteIp skips it. */
            if (tracker->hasEntry(qA_id))
            {
                tracker->removeEntry(qA_id);
            }
            continue;
        }
        break;
    }

    /* PerformBSM consumes M and qA, removes Alice's QLT entry, and returns the BSM result. */
    auto bsm_msg = m_protocol->PerformBSM(M, qA);
    recordTeleportation(M);

    auto bitId1 = GetNextClassicalBitId().fetch_add(1, std::memory_order_relaxed);
    auto bitId2 = GetNextClassicalBitId().fetch_add(1, std::memory_order_relaxed);
    m_classicalMemory->store_bit(std::make_shared<Bit>(bitId1, bsm_msg.GetBit1()));
    m_classicalMemory->store_bit(std::make_shared<Bit>(bitId2, bsm_msg.GetBit2()));

    ClassicalMessage msg(bsm_msg.GetBit1(), bsm_msg.GetBit2(),
                         bsm_msg.GetSource(), bsm_msg.GetDestination(),
                         bsm_msg.GetBellType(), qB_id);

    NS_LOG_INFO("TeleportationClient: BSM performed on qubit " << qubitId
                << ". Bits=[" << bsm_msg.GetBit1() << "," << bsm_msg.GetBit2()
                << "]. Sending correction to " << peerIp
                << " for Bob's qubit " << qB_id << ".");

    SendClassicalBits(msg);
}

bool TeleportationClient::ValidateRequest()
{
    if (!m_socket || m_peerAddress == Address())
    {
        return false;
    }
    return true;
}

void TeleportationClient::SendClassicalBits(
    const ClassicalMessage& msg)
{
    if (!m_socket)
    {
        return;
    }

    auto packet = m_protocol->BuildPacket(msg);
    m_socket->Send(packet);
}

void TeleportationClient::HandleRead(Ptr<Socket> socket)
{
    Ptr<Packet> packet = socket->Recv();
    if (!packet)
    {
        return;
    }

    ClassicalMessage msg = m_protocol->DecodePacket(packet);
    if (!m_classicalMemory)
    {
        return;
    }

    auto bitId1 = GetNextClassicalBitId().fetch_add(1, std::memory_order_relaxed);
    auto bitId2 = GetNextClassicalBitId().fetch_add(1, std::memory_order_relaxed);
    m_classicalMemory->store_bit(std::make_shared<Bit>(bitId1, msg.GetBit1()));
    m_classicalMemory->store_bit(std::make_shared<Bit>(bitId2, msg.GetBit2()));
}

bool TeleportationClient::SetQuantumMemory(Ptr<QuantumMemory> memory)
{
    if (!memory)
    {
        return false;
    }
    m_quantumMemory = memory;
    return true;
}

bool TeleportationClient::SetClassicalMemory(Ptr<ClassicalMemory> memory)
{
    if (!memory)
    {
        return false;
    }
    m_classicalMemory = memory;
    return true;
}

void TeleportationClient::SetPeerAddress(const Address& address)
{
    m_peerAddress = address;
}

void TeleportationClient::SetLocalAddress(const Address& address)
{
    m_localAddress = address;
}

bool TeleportationClient::StoreTeleportationQubit(const std::shared_ptr<Qubit>& qubit)
{
    if (!qubit || !m_quantumMemory)
    {
        return false;
    }
    return m_quantumMemory->store_state(qubit);
}

void TeleportationClient::recordTeleportation(const std::shared_ptr<Qubit>& qubit)
{
    if (!qubit) return;

    auto node = GetNode();
    if (!node) return;

    rapidjson::StringBuffer str_buf;
    rapidjson::Writer<rapidjson::StringBuffer> writer(str_buf);
    writer.StartObject();
    writer.Key("event");
    writer.String("teleportation performed");
    writer.Key("fidelity");
    writer.Double(static_cast<double>(qubit->GetFidelity()));
    writer.EndObject();

    std::string agent = std::to_string(node->GetId()) + ".teleportation_client";
    Database::get().storeKeyValue(
        agent,
        std::string("teleportation"),
        std::string(str_buf.GetString())
    );
}

}
