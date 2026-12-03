/***********************************************************************************************//**
 *  HeraldingProcessor — NS-3 Application that processes any outcoming/incoming heralds
 *  Triggered upon flying qubit receival (success herald), qubit discarding (discard herald), and swapping (swap herald)
 *  Connected to port 5555 by default for IP/TDP communication
 *
 *  @class      HeraldingProcessor
 *  @author     QNSat - Pol Gálvez Casasus (PGC), pol.galvez.casasus@estudiantat.upc.edu
 *  @date       2026-jun-04
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#ifndef HERALDING_PROCESSOR_HPP
#define HERALDING_PROCESSOR_HPP

#include <ns3/ipv4-l3-protocol.h>
#include <ns3/application.h>
#include <ns3/socket.h>
#include <ns3/ipv4-address.h>
#include "HeraldHeader.hpp"
#include "QuantumLinkTracker.hpp"
#include "OpticalCoordinator.hpp"
#include "QuantumMemory.hpp"

#include <deque>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include <ns3/ipv4.h>

class HeraldingProcessor : public ns3::Application
{
public:
    HeraldingProcessor();
    ~HeraldingProcessor() override;

    static ns3::TypeId GetTypeId();

    // Send herald to source node when a qubit is correctly retrieved
    /* partner = the sender's half; carried in newParticleId only when SetSuccessCarriesPartner(true)
     * (Phase 1 parallel mode: lets the sender answer a late herald with a discard herald) */
    void SendSuccessHerald(ns3::Ipv4Address dest_ip, uint64_t sourceParticleId, uint64_t partner = 0)
        { SendHerald(dest_ip, HeraldType::QUBIT_RETRIEVED, sourceParticleId, ns3::Ipv4Address(),
                     m_successCarriesPartner ? partner : 0); }
    void SetSuccessCarriesPartner(bool on) { m_successCarriesPartner = on; }
    /* Phase 1 (M10.3): heralds waiting in the application queue toward `peer` (0 without TCP) */
    std::size_t QueueLength(ns3::Ipv4Address peer) const;

    /* Phase 1 (M6 / M4): radio line-of-sight windows [t0, t1) of the link to `peer` (seconds).
     * TCP: one connection per window (initiator connects at t0, the other end accepts), closed at
     * t1; heralds wait in a per-peer FIFO and leave it only when TCP has acknowledged them.
     * B0 gating: an abstract herald is held until the link is in a window. */
    struct Window { double t0; double t1; };
    void SetLinkWindows(ns3::Ipv4Address peer, const std::vector<Window>& windows, bool initiator);
    /* Radio's own line-of-sight test for the link (current positions): the initiator connects only once
     * it passes (polled every 5 ms after the window start), so no SYN is lost at the window edge. */
    void SetLosProbe(ns3::Ipv4Address peer, std::function<bool()> probe) { m_peers[peer.Get()].losProbe = std::move(probe); }
    void SetTcpTransport(bool on) { m_tcp = on; }
    void SetB0Gating(bool on) { m_b0Gating = on; }

    /* Phase 1 (M6.6 / M10.4): per-peer TCP counters (segments by kind, bytes on air incl. IPv4 20 B
     * and device 14 B) and herald counters; cumulative over the run. */
    struct TcpStats {
        uint64_t syn = 0, synAck = 0, pureAck = 0, data = 0, fin = 0, rst = 0;
        uint64_t bytesAir = 0, dataBytesAir = 0, ackBytesAir = 0, ctlBytesAir = 0, payloadBytes = 0;
        uint64_t heraldsPushed = 0, heraldsAcked = 0, requeued = 0, dupRx = 0, connects = 0, connFail = 0;
        uint64_t retx = 0;            /* data segments starting below the highest byte already sent */
    };
    const TcpStats& GetTcpStats(ns3::Ipv4Address peer) const;
    /* node-level losses below TCP (M10.2 / check 2), cumulative */
    struct NetStats {
        uint64_t ipDrop = 0, arpDrop = 0, devDrop = 0, devSilent = 0, devTx = 0;
    };
    const NetStats& GetNetStats() const { return m_net; }

    /* Called (via callback) by QuantumMemory when a particle is removed.
     * Sends a discard herald to the partner node when cause == LOW_FIDELITY. */
    void OnDiscardedParticle(uint64_t particle_id, RemovalCause cause);

    // Send herald to partner node when a qubit is discarded from memory (low fidelity or retrieval error)
    void SendDiscardHerald(ns3::Ipv4Address dest_ip, uint64_t sourceParticleId)
        { SendHerald(dest_ip, HeraldType::QUBIT_DISCARDED, sourceParticleId, ns3::Ipv4Address(), 0); }

    // Send herald to partner node when a qubit is swapped, so they can update their entanglement partner
    void SendSwapHerald(ns3::Ipv4Address dest_ip, uint64_t sourceParticleId,
                    ns3::Ipv4Address newPartnerIP, uint64_t newParticleId,
                    QuantumState::BellPairType bell_pair_type)
        { SendHerald(dest_ip, HeraldType::QUBIT_SWAPPED, sourceParticleId, newPartnerIP, newParticleId, bell_pair_type); }

    /* E3 (journal): extra one-way signalling delay applied on the RECEIVE side, i.e. a herald is
     * dispatched `delay` after it leaves the classical stack (emulates e.g. a GEO relay without
     * letting the herald miss the end of the LEO radio pass). Zero (default) keeps the original
     * same-event dispatch, bit-identical to the pre-E3 behaviour. */
    void SetExtraRxDelay(ns3::Time delay) { m_extraRxDelay = delay; }
    ns3::Time GetExtraRxDelay(void) const { return m_extraRxDelay; }

    /* B0 (journal): idealised classical network. When enabled, heralds bypass the ns-3 stack and
     * are delivered to the destination HeraldingProcessor after a fixed `delay` (plus the E3 extra
     * delay of the receiver), regardless of radio visibility, queueing or serialisation. */
    void SetAbstractNetwork(bool enabled, ns3::Time delay) { m_abstract = enabled; m_abstractDelay = delay; }
    /* B0 / oracle latency "light": in abstract mode, add the straight-line light time between the
     * two nodes at send time to the fixed delay. */
    void SetAbstractLightTime(bool enabled) { m_abstractLight = enabled; }

protected:
    // ns3::Application lifecycle hooks
    void StartApplication() override;
    void StopApplication() override;

    void SendHerald(ns3::Ipv4Address destination, HeraldType type,
                    uint64_t sourceParticleId, ns3::Ipv4Address newPartnerIP,
                    uint64_t newParticleId = 0,
                    QuantumState::BellPairType bell_pair_type = QuantumState::BellPairType::PHI_PLUS);

private:
    /* ---- Phase 1 TCP transport ---- */
    struct QEntry {
        HeraldHeader hdr;
        ns3::Time    enqueued;
        bool         pushed = false;
        uint64_t     endOffset = 0;   /* bytes written on the current connection up to its end */
        ns3::Time    pushedAt;        /* handed to TCP (latest connection) */
        bool         onAir = false;   /* first transmission logged */
    };
    struct Peer {
        std::vector<Window>   windows;
        bool                  initiator = false;
        std::deque<QEntry>    queue;
        ns3::Ptr<ns3::Socket> sock;
        bool                  up = false;
        uint64_t              written = 0;
        uint32_t              sndBuf = 0;
        ns3::Time             openedAt;
        bool                  opening = false;
        uint32_t              isn = 0;               /* current connection: our initial sequence number */
        uint16_t              sport = 0, dport = 0;  /* current connection: our port, peer port */
        bool                  isnKnown = false;
        uint64_t              highSent = 0;          /* current connection: highest byte offset sent */
        std::function<bool()> losProbe;
        TcpStats              stats;
    };
    bool m_tcp = false;
    bool m_b0Gating = false;
    std::map<uint32_t, Peer> m_peers;                           /* key: peer IPv4 */
    ns3::Ptr<ns3::Socket> m_listen;
    std::map<ns3::Socket*, std::string> m_rxBuf;                /* stream reassembly per socket */
    std::vector<ns3::Ptr<ns3::Socket>> m_stale;                 /* closed connections, still receiving */
    std::set<std::tuple<uint8_t, uint32_t, uint64_t>> m_seen;   /* M6.9 receive dedup */
    bool m_tcpCfgLogged = false;
    /* M10.2 device-queue term: heralds whose first segment left IP, waiting for the device to start sending it */
    struct PendingPush { uint8_t type; uint64_t pid; uint32_t peer; ns3::Time enqueued, pushedAt, ipTx; };
    std::map<uint64_t, std::vector<PendingPush>> m_devPending;   /* key: packet uid */
    bool     m_devTrace = false;
    NetStats m_net;
    void   LogPush(const PendingPush& e, double waitDev);
    void   OnDevTxStart(ns3::Ptr<const ns3::Packet> p);
    void   OnDevDrop(ns3::Ptr<const ns3::Packet> p) { m_net.devDrop++; m_devPending.erase(p->GetUid()); }
    void   OnDevSilent(ns3::Ptr<const ns3::Packet> p) { m_net.devSilent++; m_devPending.erase(p->GetUid()); }
    void   OnArpDrop(ns3::Ptr<const ns3::Packet>) { m_net.arpDrop++; }
    void   OnIpDrop(const ns3::Ipv4Header&, ns3::Ptr<const ns3::Packet>, ns3::Ipv4L3Protocol::DropReason,
                    ns3::Ptr<ns3::Ipv4>, uint32_t) { m_net.ipDrop++; }

    void   WindowOpen(uint32_t peer);
    void   WindowClose(uint32_t peer);
    bool   InWindow(const Peer& p, double t) const;
    void   AttachConnection(uint32_t peer, ns3::Ptr<ns3::Socket> s);
    void   Flush(uint32_t peer);
    void   OnTxSpace(uint32_t peer, ns3::Ptr<ns3::Socket> s, uint32_t available);
    void   OnConnected(uint32_t peer, ns3::Ptr<ns3::Socket> s);
    void   OnConnectFail(uint32_t peer, ns3::Ptr<ns3::Socket> s);
    bool   OnAcceptRequest(ns3::Ptr<ns3::Socket> s, const ns3::Address& from);
    void   OnAccepted(ns3::Ptr<ns3::Socket> s, const ns3::Address& from);
    void   HandleTcpReceive(ns3::Ptr<ns3::Socket> s);
    void   OnIpTx(ns3::Ptr<const ns3::Packet> p, ns3::Ptr<ns3::Ipv4> ipv4, uint32_t iface);
    static void TxSpaceThunk(HeraldingProcessor* hp, uint32_t peer, ns3::Ptr<ns3::Socket> s, uint32_t a)
        { hp->OnTxSpace(peer, s, a); }
    static void ConnOkThunk(HeraldingProcessor* hp, uint32_t peer, ns3::Ptr<ns3::Socket> s) { hp->OnConnected(peer, s); }
    static void ConnFailThunk(HeraldingProcessor* hp, uint32_t peer, ns3::Ptr<ns3::Socket> s) { hp->OnConnectFail(peer, s); }
    void   AckProgress(uint32_t peer, Peer& p, ns3::Ptr<ns3::Socket> s);

    void HandleReceive(ns3::Ptr<ns3::Socket> socket);
    void DispatchHerald(const HeraldHeader& hdr);
    /* Entry point for every received herald (stack or abstract path); applies m_extraRxDelay. */
    void DeliverHerald(const HeraldHeader& hdr);

    // Process that follows the receival of each type of herald
    // DispatchHerald() differentiates the type and triggers one of these functions
    void onSuccessHerald(const HeraldHeader& hdr);
    void onDiscardHerald(const HeraldHeader& hdr);
    void onSwapHerald(const HeraldHeader& hdr);

    ns3::Ptr<ns3::Socket> m_socket;
    uint16_t              m_port;
    ns3::Time             m_extraRxDelay;
    bool                  m_abstract;
    bool                  m_successCarriesPartner = false;   /* Phase 1 parallel mode */
    ns3::Time             m_abstractDelay;
    bool      m_abstractLight = false;
};

#endif /* HERALDING_PROCESSOR_HPP */