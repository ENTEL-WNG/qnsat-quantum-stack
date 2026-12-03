/***********************************************************************************************//**
 *  HeraldingProcessor implementation.
 *  @class      HeraldingProcessor
 *  @author     QNSat - Pol Gálvez Casasus (PGC), pol.galvez.casasus@estudiantat.upc.edu
 *  @date       2026-jun-04
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#include "HeraldingProcessor.hpp"
#include <ns3/log.h>
#include <ns3/udp-socket-factory.h>
#include <ns3/tcp-socket-factory.h>
#include <ns3/tcp-socket-base.h>
#include <ns3/tcp-header.h>
#include <ns3/ipv4-header.h>
#include <ns3/ipv4-l3-protocol.h>
#include <ns3/boolean.h>
#include <ns3/uinteger.h>
#include <ns3/inet-socket-address.h>
#include <ns3/simulator.h>
#include <ns3/node-list.h>
#include <ns3/ipv4.h>
#include <ns3/arp-l3-protocol.h>
#include <ns3/pointer.h>
#include <ns3/nstime.h>
#include "Lifecycle.hpp"
#include "Oracle.hpp"
#include <map>
#include <tuple>
#include <cmath>
#include <limits>
#include <algorithm>

NS_LOG_COMPONENT_DEFINE("HeraldingProcessor");
NS_OBJECT_ENSURE_REGISTERED(HeraldingProcessor);

/* E7: simulation-side bookkeeping of herald send times (never on the wire), keyed by
 * (type, source node, source particle, destination), to log the age of information at receipt. */
namespace {
using HeraldKey = std::tuple<uint8_t, uint32_t, uint64_t, uint32_t>;
std::map<HeraldKey, ns3::Time>& HeraldSendTimes() { static std::map<HeraldKey, ns3::Time> m; return m; }
const char* HeraldTypeName(HeraldType t)
{
    switch (t) {
        case HeraldType::QUBIT_RETRIEVED: return "retrieved";
        case HeraldType::QUBIT_DISCARDED: return "discarded";
        case HeraldType::QUBIT_SWAPPED:   return "swapped";
    }
    return "unknown";
}
}

HeraldingProcessor::HeraldingProcessor()
    : m_socket(nullptr), m_port(5555),
      m_extraRxDelay(ns3::Seconds(0)), m_abstract(false), m_abstractDelay(ns3::Seconds(0))
{}

HeraldingProcessor::~HeraldingProcessor() {}

ns3::TypeId HeraldingProcessor::GetTypeId()
{
    static ns3::TypeId tid = ns3::TypeId("HeraldingProcessor")
        .SetParent<ns3::Application>()
        .AddConstructor<HeraldingProcessor>();
    return tid;
}

void HeraldingProcessor::StartApplication()
{
    // Create and bind the listening socket
    if (!m_socket)
    {
        m_socket = ns3::Socket::CreateSocket(
            GetNode(), ns3::UdpSocketFactory::GetTypeId());

        ns3::InetSocketAddress local =
            ns3::InetSocketAddress(ns3::Ipv4Address::GetAny(), m_port);
        m_socket->Bind(local);
    }
    m_socket->SetRecvCallback(
        ns3::MakeCallback(&HeraldingProcessor::HandleReceive, this));

    if (m_tcp)
    {
        /* Phase 1 TCP: every node listens (the non-initiator end accepts), Nagle off */
        m_listen = ns3::Socket::CreateSocket(GetNode(), ns3::TcpSocketFactory::GetTypeId());
        m_listen->SetAttribute("TcpNoDelay", ns3::BooleanValue(true));
        m_listen->Bind(ns3::InetSocketAddress(ns3::Ipv4Address::GetAny(), m_port));
        m_listen->Listen();
        m_listen->SetAcceptCallback(ns3::MakeCallback(&HeraldingProcessor::OnAcceptRequest, this),
                                    ns3::MakeCallback(&HeraldingProcessor::OnAccepted, this));
        /* segment accounting at the IPv4 layer: every TCP segment of this node exactly once */
        if (auto l3 = GetNode()->GetObject<ns3::Ipv4L3Protocol>())
        {
            l3->TraceConnectWithoutContext("Tx", ns3::MakeCallback(&HeraldingProcessor::OnIpTx, this));
            l3->TraceConnectWithoutContext("Drop", ns3::MakeCallback(&HeraldingProcessor::OnIpDrop, this));
        }
        if (auto arp = GetNode()->GetObject<ns3::ArpL3Protocol>())
            arp->TraceConnectWithoutContext("Drop", ns3::MakeCallback(&HeraldingProcessor::OnArpDrop, this));
        /* devices that expose the Phase 1 traces (SpaceNetDevice): device-queue time and losses */
        for (uint32_t i = 0; i < GetNode()->GetNDevices(); ++i)
        {
            auto d = GetNode()->GetDevice(i);
            if (d->TraceConnectWithoutContext("TxStart", ns3::MakeCallback(&HeraldingProcessor::OnDevTxStart, this)))
            {
                m_devTrace = true;
                d->TraceConnectWithoutContext("QueueDrop", ns3::MakeCallback(&HeraldingProcessor::OnDevDrop, this));
                d->TraceConnectWithoutContext("SilentLoss", ns3::MakeCallback(&HeraldingProcessor::OnDevSilent, this));
            }
        }
    }
    if (m_tcp || m_b0Gating)
    {
        const double now = ns3::Simulator::Now().GetSeconds();
        for (auto& [ip, p] : m_peers)
            for (const auto& w : p.windows)
            {
                if (!(w.t1 > now)) continue;
                if (m_tcp)
                {
                    ns3::Simulator::Schedule(ns3::Seconds(std::max(0.0, w.t0 - now)),
                                             &HeraldingProcessor::WindowOpen, this, ip);
                    if (std::isfinite(w.t1))
                        ns3::Simulator::Schedule(ns3::Seconds(w.t1 - now), &HeraldingProcessor::WindowClose, this, ip);
                }
            }
    }
}

void HeraldingProcessor::StopApplication()
{
    if (m_socket)
    {
        m_socket->SetRecvCallback(ns3::MakeNullCallback<void, ns3::Ptr<ns3::Socket>>());
        m_socket->Close();
        m_socket = nullptr;
    }
    if (m_listen) { m_listen->Close(); m_listen = nullptr; }
}

// If a particle is removed from memory due to low fidelity, a discard herald is sent to the partner node
void HeraldingProcessor::OnDiscardedParticle(uint64_t particle_id, RemovalCause cause)
{
    // if (cause != RemovalCause::LOW_FIDELITY) return;
    
    ns3::Ptr<QuantumLinkTracker> qlt = GetNode()->GetObject<QuantumLinkTracker>();

    if(!(qlt->hasEntry(particle_id))){
        return;
    }

    const auto& log = qlt->getEntry(particle_id);
    SendDiscardHerald(log.m_remote_ip, particle_id);
}

void HeraldingProcessor::SendHerald(ns3::Ipv4Address destination,
                                    HeraldType type,
                                    uint64_t sourceParticleId,
                                    ns3::Ipv4Address newPartnerIP,
                                    uint64_t newParticleId,
                                    QuantumState::BellPairType bell_pair_type)
{
    HeraldHeader hdr;
    hdr.SetType(type);
    hdr.SetSourceNodeId(GetNode()->GetId());
    hdr.SetSourceParticleId(sourceParticleId);
    hdr.SetNewPartnerIP(newPartnerIP);
    hdr.SetNewParticleId(newParticleId);
    hdr.SetBellPairType(bell_pair_type);

    if (Lifecycle::Enabled())
    {
        HeraldSendTimes()[HeraldKey(static_cast<uint8_t>(type), GetNode()->GetId(), sourceParticleId,
                                    destination.Get())] = ns3::Simulator::Now();
        Lifecycle::Event(GetNode()->GetId(), "herald_tx")
            .str("type", HeraldTypeName(type))
            .u64("pid", sourceParticleId)
            .u64("new_pid", newParticleId)
            .u64("dst_ip", destination.Get());
    }

    if (m_tcp && !m_abstract)
    {
        auto pit = m_peers.find(destination.Get());
        if (pit != m_peers.end())
        {
            pit->second.queue.push_back(QEntry{hdr, ns3::Simulator::Now()});
            Flush(destination.Get());
            return;
        }
        NS_LOG_WARN("HeraldingProcessor (tcp): no link to " << destination << ", sent over UDP");
    }

    if (m_abstract)
    {
        /* Phase 1 (M4.1) B0 gating: a herald goes out only while B1 could also send it, i.e. while
         * the radio link is in line of sight; otherwise it waits for the next window start. */
        ns3::Time hold = ns3::Seconds(0);
        if (m_b0Gating)
        {
            auto pit = m_peers.find(destination.Get());
            if (pit != m_peers.end())
            {
                const double now = ns3::Simulator::Now().GetSeconds();
                if (!InWindow(pit->second, now))
                {
                    double next = std::numeric_limits<double>::infinity();
                    for (const auto& w : pit->second.windows) if (w.t0 > now) { next = std::min(next, w.t0); }
                    if (!std::isfinite(next))
                    {
                        if (Lifecycle::Enabled())
                            Lifecycle::Event(GetNode()->GetId(), "herald_drop").str("type", HeraldTypeName(type))
                                .u64("pid", sourceParticleId).str("why", "no_window");
                        return;
                    }
                    hold = ns3::Seconds(next - now);
                }
            }
        }
        /* B0: deliver directly to the HeraldingProcessor owning `destination` */
        for (auto it = ns3::NodeList::Begin(); it != ns3::NodeList::End(); ++it)
        {
            ns3::Ptr<ns3::Ipv4> ipv4 = (*it)->GetObject<ns3::Ipv4>();
            if (!ipv4 || ipv4->GetInterfaceForAddress(destination) < 0) continue;
            for (uint32_t i = 0; i < (*it)->GetNApplications(); ++i)
            {
                auto hp = ns3::DynamicCast<HeraldingProcessor>((*it)->GetApplication(i));
                if (!hp) continue;
                ns3::Time delay = m_abstractDelay + hold;
                if (m_abstractLight)
                    delay += ns3::Seconds(Oracle::LightTime(GetNode()->GetId(), (*it)->GetId(),
                                                            ns3::Simulator::Now() + hold));
                ns3::Simulator::ScheduleWithContext((*it)->GetId(), delay,
                    [hp, hdr]() { hp->DeliverHerald(hdr); });
                return;
            }
        }
        NS_LOG_WARN("HeraldingProcessor (abstract): no HeraldingProcessor owns " << destination);
        return;
    }

    ns3::Ptr<ns3::Packet> pkt = ns3::Create<ns3::Packet>();
    pkt->AddHeader(hdr);

    ns3::InetSocketAddress remote(destination, m_port);
    m_socket->SendTo(pkt, 0, remote);
}

void HeraldingProcessor::HandleReceive(ns3::Ptr<ns3::Socket> socket)
{
    ns3::Ptr<ns3::Packet> pkt;
    ns3::Address from;

    while ((pkt = socket->RecvFrom(from)) != nullptr)
    {
        HeraldHeader hdr;
        pkt->RemoveHeader(hdr);
        DeliverHerald(hdr);
    }
}

void HeraldingProcessor::DeliverHerald(const HeraldHeader& hdr)
{
    if (m_extraRxDelay.IsZero())
    {
        DispatchHerald(hdr);
        return;
    }
    ns3::Simulator::Schedule(m_extraRxDelay, [this, hdr]() { DispatchHerald(hdr); });
}

void HeraldingProcessor::DispatchHerald(const HeraldHeader& hdr)
{
    if (Lifecycle::Enabled())
    {
        /* Destination = this node's primary address (interface 1), as used by the senders */
        uint32_t self_ip = GetNode()->GetObject<ns3::Ipv4>()->GetAddress(1, 0).GetLocal().Get();
        HeraldKey key(static_cast<uint8_t>(hdr.GetType()), hdr.GetSourceNodeId(),
                      hdr.GetSourceParticleId(), self_ip);
        auto& m = HeraldSendTimes();
        auto it = m.find(key);
        Lifecycle::Event e(GetNode()->GetId(), "herald_rx");
        e.str("type", HeraldTypeName(hdr.GetType()))
         .u64("pid", hdr.GetSourceParticleId())
         .u64("src", hdr.GetSourceNodeId())
         .u64("new_pid", hdr.GetNewParticleId());
        if (it != m.end()) { e.dbl("age", (ns3::Simulator::Now() - it->second).GetSeconds()); m.erase(it); }
    }

    switch (hdr.GetType())
    {
        case HeraldType::QUBIT_RETRIEVED:
            // Notify QLT: new log entry for hdr.GetSourceParticleId()
            // Stops coordinator timeout
            onSuccessHerald(hdr);
            NS_LOG_INFO("Herald QUBIT_RETRIEVED from node " << hdr.GetSourceNodeId());
            break;

        case HeraldType::QUBIT_DISCARDED:
            // Notify QLT: erase log entry for hdr.GetSourceParticleId()
            // Erase our partner qubit from memory
            onDiscardHerald(hdr);
            NS_LOG_INFO("Herald QUBIT_DISCARDED from node " << hdr.GetSourceNodeId());
            break;

        case HeraldType::QUBIT_SWAPPED:
            // Notify QLT: update partner to hdr.GetNewPartnerIP() / hdr.GetNewParticleId()
            onSwapHerald(hdr);
            NS_LOG_INFO("Herald QUBIT_SWAPPED from node " << hdr.GetSourceNodeId());
            break;
    }
}

// Notifies QLT and stops timeout in coordinator (everything is done by OpticalCoordinator's onSuccess() function)
void HeraldingProcessor::onSuccessHerald(const HeraldHeader& hdr)
{
    uint64_t remote_id = hdr.GetSourceParticleId();
    uint32_t remote_node_id = hdr.GetSourceNodeId();

    /* OC may be installed via AddApplication (not in the aggregate) or via AggregateObject */
    ns3::Ptr<OpticalCoordinator> opC = GetNode()->GetObject<OpticalCoordinator>();
    if (!opC) {
        for (uint32_t i = 0; i < GetNode()->GetNApplications(); ++i) {
            opC = ns3::DynamicCast<OpticalCoordinator>(GetNode()->GetApplication(i));
            if (opC) break;
        }
    }
    if (!opC) {
        NS_LOG_WARN("HeraldingProcessor: no OpticalCoordinator on node " << GetNode()->GetId());
        return;
    }
    opC->onSuccess(remote_id, remote_node_id, hdr.GetNewParticleId());
}

// Notifies QLT and erases the local partner for the discarded particle
void HeraldingProcessor::onDiscardHerald(const HeraldHeader& hdr)
{
    ns3::Ptr<QuantumLinkTracker> qlt = GetNode()->GetObject<QuantumLinkTracker>();
    if(!qlt) {
        NS_LOG_WARN("onDiscardHerald: no QuantumLinkTracker attached to this node");
        return;
    }

    /* Both ends' coherence timers can fire nearly simultaneously: our side may have
     * already cleaned up the QLT entry before the remote's discard herald arrives.
     * In that case the discard is redundant — silently drop the herald. */
    uint64_t local_id;
    try {
        local_id = qlt->findLocalByRemoteParticle(hdr.GetSourceParticleId());
    } catch (const std::out_of_range&) {
        NS_LOG_INFO("onDiscardHerald: remote particle " << hdr.GetSourceParticleId()
                    << " already removed locally — ignoring redundant discard herald.");
        return;
    }

    ns3::Ptr<QuantumMemory> qmem = GetNode()->GetObject<QuantumMemory>();
    try {
        qmem->remove_state(local_id, "discard_herald");   /* Phase 1 M3.5: orphan freed by the herald */
    } catch (const std::runtime_error&) {
        /* QM slot already cleared (coherence timer fired on our side first). */
    }

    qlt->removeEntry(local_id);
}

// Notifies QLT: updates the entanglement partner and Bell pair type after a swap
void HeraldingProcessor::onSwapHerald(const HeraldHeader& hdr)
{
    ns3::Ptr<QuantumLinkTracker> qlt = GetNode()->GetObject<QuantumLinkTracker>();
    if(!qlt) {
        NS_LOG_WARN("onSwapHerald: no QuantumLinkTracker attached to this node");
        return;
    }
    /* The local half may already be gone (e.g. discarded by its coherence timer) when the
     * repeater's swap herald arrives. Same race as onDiscardHerald: drop the stale herald instead
     * of letting std::out_of_range terminate the simulation. */
    uint64_t local_id;
    try {
        local_id = qlt->findLocalByRemoteParticle(hdr.GetSourceParticleId());
    } catch (const std::out_of_range&) {
        NS_LOG_WARN("onSwapHerald: remote particle " << hdr.GetSourceParticleId()
                    << " has no local entry (already removed) — ignoring stale swap herald.");
        return;
    }
    qlt->updateEntry(local_id, hdr.GetNewParticleId(), hdr.GetNewPartnerIP(), hdr.GetBellPairType());

    /* Common consumer (E4): the end-to-end pair is usable once both ends know it */
    if (Oracle::ConsumerEnabled())
    {
        for (auto it = ns3::NodeList::Begin(); it != ns3::NodeList::End(); ++it)
        {
            ns3::Ptr<ns3::Ipv4> ipv4 = (*it)->GetObject<ns3::Ipv4>();
            if (!ipv4 || ipv4->GetInterfaceForAddress(hdr.GetNewPartnerIP()) < 0) continue;
            Oracle::OnSwapKnown(GetNode()->GetId(), local_id, hdr.GetNewParticleId(), (*it)->GetId());
            break;
        }
    }
}
std::size_t HeraldingProcessor::QueueLength(ns3::Ipv4Address peer) const
{
    auto it = m_peers.find(peer.Get());
    return it == m_peers.end() ? 0 : it->second.queue.size();   /* UDP / abstract: always empty */
}

/* ===================================================================== Phase 1: TCP per contact */

void HeraldingProcessor::SetLinkWindows(ns3::Ipv4Address peer, const std::vector<Window>& windows, bool initiator)
{
    auto& p = m_peers[peer.Get()];
    p.windows   = windows;
    p.initiator = initiator;
}

const HeraldingProcessor::TcpStats& HeraldingProcessor::GetTcpStats(ns3::Ipv4Address peer) const
{
    static const TcpStats none;
    auto it = m_peers.find(peer.Get());
    return it == m_peers.end() ? none : it->second.stats;
}

bool HeraldingProcessor::InWindow(const Peer& p, double t) const
{
    for (const auto& w : p.windows) if (t >= w.t0 && t < w.t1) return true;
    return false;
}

void HeraldingProcessor::WindowOpen(uint32_t peer)
{
    auto& p = m_peers[peer];
    if (!p.opening) { p.opening = true; p.openedAt = ns3::Simulator::Now(); }
    if (!p.initiator || p.sock) return;   /* the other end connects; we accept */
    if (p.losProbe && !p.losProbe() && InWindow(p, ns3::Simulator::Now().GetSeconds() + 0.005))
    {
        ns3::Simulator::Schedule(ns3::MilliSeconds(5), &HeraldingProcessor::WindowOpen, this, peer);
        return;
    }

    auto s = ns3::Socket::CreateSocket(GetNode(), ns3::TcpSocketFactory::GetTypeId());
    s->SetAttribute("TcpNoDelay", ns3::BooleanValue(true));
    s->Bind();
    s->SetConnectCallback(ns3::MakeBoundCallback(&HeraldingProcessor::ConnOkThunk, this, peer),
                          ns3::MakeBoundCallback(&HeraldingProcessor::ConnFailThunk, this, peer));
    s->SetRecvCallback(ns3::MakeCallback(&HeraldingProcessor::HandleTcpReceive, this));
    p.sock = s;
    p.up   = false;
    s->Connect(ns3::InetSocketAddress(ns3::Ipv4Address(peer), m_port));
}

void HeraldingProcessor::OnConnected(uint32_t peer, ns3::Ptr<ns3::Socket> s)
{
    auto& p = m_peers[peer];
    if (s != p.sock) return;
    AttachConnection(peer, s);
}

void HeraldingProcessor::OnConnectFail(uint32_t peer, ns3::Ptr<ns3::Socket> s)
{
    auto& p = m_peers[peer];
    p.stats.connFail++;
    if (s != p.sock) return;
    p.sock = nullptr;
    if (Lifecycle::Enabled())
        Lifecycle::Event(GetNode()->GetId(), "tcp_fail").u64("peer", peer);
    if (InWindow(p, ns3::Simulator::Now().GetSeconds())) WindowOpen(peer);   /* retry within the window */
}

bool HeraldingProcessor::OnAcceptRequest(ns3::Ptr<ns3::Socket>, const ns3::Address& from)
{
    const uint32_t peer = ns3::InetSocketAddress::ConvertFrom(from).GetIpv4().Get();
    auto it = m_peers.find(peer);
    return it != m_peers.end() && !it->second.initiator && InWindow(it->second, ns3::Simulator::Now().GetSeconds());
}

void HeraldingProcessor::OnAccepted(ns3::Ptr<ns3::Socket> s, const ns3::Address& from)
{
    const uint32_t peer = ns3::InetSocketAddress::ConvertFrom(from).GetIpv4().Get();
    s->SetRecvCallback(ns3::MakeCallback(&HeraldingProcessor::HandleTcpReceive, this));
    auto& p = m_peers[peer];
    if (p.sock && p.sock != s)
    {
        /* a newer connection wins; what the old one had not seen acknowledged goes back to unsent */
        if (p.up) AckProgress(peer, p, p.sock);
        for (auto& e : p.queue) if (e.pushed) { e.pushed = false; e.onAir = false; p.stats.requeued++; }
        p.sock->SetSendCallback(ns3::MakeNullCallback<void, ns3::Ptr<ns3::Socket>, uint32_t>());
        m_stale.push_back(p.sock);
    }
    p.sock = s;
    AttachConnection(peer, s);
}

void HeraldingProcessor::AttachConnection(uint32_t peer, ns3::Ptr<ns3::Socket> s)
{
    auto& p = m_peers[peer];
    p.up      = true;
    p.written = 0;        /* isn / ports were set from our SYN or SYN-ACK of this connection (OnIpTx) */
    ns3::UintegerValue sb;
    s->GetAttribute("SndBufSize", sb);
    p.sndBuf  = static_cast<uint32_t>(sb.Get());
    s->SetSendCallback(ns3::MakeBoundCallback(&HeraldingProcessor::TxSpaceThunk, this, peer));
    p.stats.connects++;
    if (Lifecycle::Enabled())
        Lifecycle::Event(GetNode()->GetId(), "tcp_up").u64("peer", peer).boolean("initiator", p.initiator)
            .dbl("setup", (ns3::Simulator::Now() - p.openedAt).GetSeconds()).u64("queued", p.queue.size());
    if (Lifecycle::Enabled() && !m_tcpCfgLogged)
    {
        /* decision 1: the parameters as the live socket holds them (paper table; proves the flags took) */
        m_tcpCfgLogged = true;
        auto u = [&](const char* a) { ns3::UintegerValue v; s->GetAttribute(a, v); return static_cast<uint64_t>(v.Get()); };
        auto t = [&](const char* a) { ns3::TimeValue v; s->GetAttribute(a, v); return v.Get().GetSeconds(); };
        auto b = [&](const char* a) { ns3::BooleanValue v; s->GetAttribute(a, v); return v.Get(); };
        ns3::PointerValue cc; s->GetAttribute("CongestionOps", cc);
        Lifecycle::Event(GetNode()->GetId(), "tcp_cfg")
            .u64("sndbuf", u("SndBufSize")).u64("rcvbuf", u("RcvBufSize")).u64("segsize", u("SegmentSize"))
            .u64("delack_count", u("DelAckCount")).dbl("delack_timeout", t("DelAckTimeout"))
            .u64("init_cwnd", u("InitialCwnd")).u64("data_retries", u("DataRetries")).u64("conn_count", u("ConnCount"))
            .dbl("conn_timeout", t("ConnTimeout")).dbl("min_rto", t("MinRto")).dbl("clock_gran", t("ClockGranularity"))
            .u64("max_window", u("MaxWindowSize")).boolean("sack", b("Sack")).boolean("timestamps", b("Timestamp"))
            .boolean("wscale", b("WindowScaling")).boolean("limited_tx", b("LimitedTransmit")).boolean("nodelay", b("TcpNoDelay"))
            .str("cc", cc.Get<ns3::Object>() ? cc.Get<ns3::Object>()->GetInstanceTypeId().GetName().c_str() : "?");
    }
    Flush(peer);
}

void HeraldingProcessor::Flush(uint32_t peer)
{
    auto& p = m_peers[peer];
    if (!p.up || !p.sock) return;
    for (auto& e : p.queue)
    {
        if (e.pushed) continue;
        const uint32_t sz = e.hdr.GetSerializedSize();
        if (p.sock->GetTxAvailable() < sz) break;   /* continue from the send callback */
        auto pkt = ns3::Create<ns3::Packet>();
        pkt->AddHeader(e.hdr);
        if (p.sock->Send(pkt) < 0) break;
        e.pushed    = true;
        p.written  += sz;
        e.endOffset = p.written;
        e.pushedAt  = ns3::Simulator::Now();
        p.stats.heraldsPushed++;   /* the herald_push row is written at its first transmission (OnIpTx) */
    }
}

void HeraldingProcessor::AckProgress(uint32_t, Peer& p, ns3::Ptr<ns3::Socket> s)
{
    const uint64_t inBuffer = p.sndBuf - s->GetTxAvailable();          /* unsent + unacknowledged */
    const uint64_t acked    = p.written >= inBuffer ? p.written - inBuffer : 0;
    while (!p.queue.empty() && p.queue.front().pushed && p.queue.front().endOffset <= acked)
    {
        p.queue.pop_front();
        p.stats.heraldsAcked++;
    }
}

void HeraldingProcessor::OnTxSpace(uint32_t peer, ns3::Ptr<ns3::Socket> s, uint32_t)
{
    auto& p = m_peers[peer];
    if (s != p.sock || !p.up) return;
    AckProgress(peer, p, s);
    Flush(peer);
}

void HeraldingProcessor::WindowClose(uint32_t peer)
{
    auto& p = m_peers[peer];
    uint64_t requeued = 0;
    if (p.sock)
    {
        if (p.up) AckProgress(peer, p, p.sock);
        /* not acknowledged: back to unsent, still at the head of the queue and in order */
        for (auto& e : p.queue) if (e.pushed) { e.pushed = false; e.onAir = false; ++requeued; }
        p.stats.requeued += requeued;
        p.sock->SetSendCallback(ns3::MakeNullCallback<void, ns3::Ptr<ns3::Socket>, uint32_t>());
        p.sock->SetConnectCallback(ns3::MakeNullCallback<void, ns3::Ptr<ns3::Socket>>(),
                                   ns3::MakeNullCallback<void, ns3::Ptr<ns3::Socket>>());
        /* No Close(): a FIN sent out of view is never acknowledged and ns-3 retransmits it without
         * limit. The connection is abandoned instead: unacknowledged data stops after DataRetries,
         * and the receive callback stays, so late segments are still delivered (dedup on receipt). */
        m_stale.push_back(p.sock);
        p.sock = nullptr;
    }
    p.up = false;
    p.opening = false;
    p.isnKnown = false;
    if (Lifecycle::Enabled())
        Lifecycle::Event(GetNode()->GetId(), "tcp_down").u64("peer", peer).u64("requeued", requeued)
            .u64("queued", p.queue.size());
}

void HeraldingProcessor::HandleTcpReceive(ns3::Ptr<ns3::Socket> s)
{
    const uint32_t frame = HeraldHeader().GetSerializedSize();
    auto& buf = m_rxBuf[ns3::PeekPointer(s)];
    ns3::Ptr<ns3::Packet> pkt;
    while ((pkt = s->Recv()) != nullptr)
    {
        std::string chunk(pkt->GetSize(), '\0');
        pkt->CopyData(reinterpret_cast<uint8_t*>(&chunk[0]), pkt->GetSize());
        buf += chunk;
    }
    ns3::Address from;
    s->GetPeerName(from);
    const uint32_t peer = ns3::InetSocketAddress::IsMatchingType(from)
        ? ns3::InetSocketAddress::ConvertFrom(from).GetIpv4().Get() : 0;
    size_t off = 0;
    while (buf.size() - off >= frame)
    {
        auto f = ns3::Create<ns3::Packet>(reinterpret_cast<const uint8_t*>(buf.data() + off), frame);
        off += frame;
        HeraldHeader hdr;
        f->RemoveHeader(hdr);
        /* M6.9: a herald re-sent after a lost ACK is processed once */
        if (!m_seen.insert({static_cast<uint8_t>(hdr.GetType()), hdr.GetSourceNodeId(), hdr.GetSourceParticleId()}).second)
        {
            if (peer) m_peers[peer].stats.dupRx++;
            continue;
        }
        DeliverHerald(hdr);
    }
    buf.erase(0, off);
}

void HeraldingProcessor::LogPush(const PendingPush& e, double waitDev)
{
    /* first transmission of a herald; waits: application queue, TCP send buffer, device queue */
    Lifecycle::Event ev(GetNode()->GetId(), "herald_push");
    ev.str("type", HeraldTypeName(static_cast<HeraldType>(e.type))).u64("pid", e.pid).u64("peer", e.peer)
      .dbl("wait", (e.ipTx - e.enqueued).GetSeconds())          /* enqueue -> leaves IP */
      .dbl("wait_app", (e.pushedAt - e.enqueued).GetSeconds())
      .dbl("wait_tcp", (e.ipTx - e.pushedAt).GetSeconds());
    if (waitDev >= 0.0) ev.dbl("wait_dev", waitDev);
}

void HeraldingProcessor::OnDevTxStart(ns3::Ptr<const ns3::Packet> p)
{
    m_net.devTx++;
    auto it = m_devPending.find(p->GetUid());
    if (it == m_devPending.end()) return;
    for (const auto& e : it->second)
        LogPush(e, (ns3::Simulator::Now() - e.ipTx).GetSeconds());
    m_devPending.erase(it);
}

void HeraldingProcessor::OnIpTx(ns3::Ptr<const ns3::Packet> packet, ns3::Ptr<ns3::Ipv4>, uint32_t)
{
    ns3::Ptr<ns3::Packet> c = packet->Copy();
    ns3::Ipv4Header ip;
    if (c->RemoveHeader(ip) == 0 || ip.GetProtocol() != 6) return;   /* TCP only */
    ns3::TcpHeader th;
    c->RemoveHeader(th);
    auto it = m_peers.find(ip.GetDestination().Get());
    if (it == m_peers.end()) return;
    auto& st = it->second.stats;
    auto& pr = it->second;
    /* M10.2 queueing split: our SYN (initiator) or SYN-ACK (acceptor) fixes the current connection */
    if (th.GetFlags() & ns3::TcpHeader::SYN)
    {
        if ((pr.initiator && !pr.up) || (!pr.initiator && (th.GetFlags() & ns3::TcpHeader::ACK)))
        {
            pr.isn = th.GetSequenceNumber().GetValue();
            pr.sport = th.GetSourcePort(); pr.dport = th.GetDestinationPort();
            pr.isnKnown = true;
            pr.highSent = 0;
        }
    }
    else if (c->GetSize() > 0 && pr.isnKnown && th.GetSourcePort() == pr.sport && th.GetDestinationPort() == pr.dport)
    {
        /* byte range of this segment on the connection -> heralds sent for the first time */
        const uint64_t off = static_cast<uint32_t>(th.GetSequenceNumber().GetValue() - pr.isn - 1);
        const uint64_t end = off + c->GetSize();
        if (off < pr.highSent) st.retx++;
        pr.highSent = std::max(pr.highSent, end);
        for (auto& e : pr.queue)
        {
            if (!e.pushed || e.onAir) continue;
            if (e.endOffset > end) break;
            if (e.endOffset <= off) continue;
            e.onAir = true;
            if (!Lifecycle::Enabled()) continue;
            PendingPush pp{static_cast<uint8_t>(e.hdr.GetType()), e.hdr.GetSourceParticleId(), it->first,
                           e.enqueued, e.pushedAt, ns3::Simulator::Now()};
            if (m_devTrace) m_devPending[packet->GetUid()].push_back(pp);   /* logged at device tx start */
            else            LogPush(pp, -1.0);
        }
    }
    const uint64_t air = packet->GetSize() + 14;                     /* + SpaceNetDevice header */
    const uint8_t fl = th.GetFlags();
    st.bytesAir += air;
    if ((fl & ns3::TcpHeader::SYN) && (fl & ns3::TcpHeader::ACK)) { st.synAck++; st.ctlBytesAir += air; }
    else if (fl & ns3::TcpHeader::SYN)                             { st.syn++;    st.ctlBytesAir += air; }
    else if (fl & ns3::TcpHeader::RST)                             { st.rst++;    st.ctlBytesAir += air; }
    else if (c->GetSize() > 0)                                     { st.data++;   st.dataBytesAir += air; st.payloadBytes += c->GetSize(); }
    else if (fl & ns3::TcpHeader::FIN)                             { st.fin++;    st.ctlBytesAir += air; }
    else                                                           { st.pureAck++; st.ackBytesAir += air; }
}
