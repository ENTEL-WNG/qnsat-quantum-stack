/***********************************************************************************************//**
 *  OpticalCoordinator implementation.
 *  @class      OpticalCoordinator
 *  @author     QNSat - Pol Gálvez Casasus (PGC), pol.galvez.casasus@estudiantat.upc.edu
 *  @date       2026-jun-06
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#include "OpticalCoordinator.hpp"
#include "EntanglementSource.hpp"
#include "Lifecycle.hpp"
#include "Oracle.hpp"
#include "HeraldingProcessor.hpp"
#include "SwappingCoordinator.hpp"
#include "Phase1.hpp"

#include <ns3/log.h>
#include <cmath>
#include <ns3/object.h>
#include <ns3/simulator.h>
#include <ns3/ipv4.h>
#include <ns3/node-list.h>

NS_LOG_COMPONENT_DEFINE("OpticalCoordinator");
NS_OBJECT_ENSURE_REGISTERED(OpticalCoordinator);

ns3::TypeId OpticalCoordinator::GetTypeId()
{
    static ns3::TypeId tid = ns3::TypeId("OpticalCoordinator")
        .SetParent<ns3::Application>()
        .SetGroupName("QuantumStack")
        .AddConstructor<OpticalCoordinator>();
    return tid;
}

OpticalCoordinator::OpticalCoordinator()
    : m_rto(ns3::Seconds(0))
{}

void OpticalCoordinator::setRto(ns3::Time rto)
{
    m_rto = rto;
}

void OpticalCoordinator::StartApplication()
{
    /* When OC is aggregated to a node rather than installed via AddApplication,
     * NS-3 still calls StartApplication through the aggregate's DoInitialize chain,
     * but m_node is never set — GetNode() returns null.  Nothing to validate. */
    ns3::Ptr<ns3::Node> node = GetNode();
    if (!node) return;

    bool hasTx = false;
    bool hasRx = false;
    uint32_t n = node->GetNDevices();
    for (uint32_t i = 0; i < n; i++) {
        auto dev = node->GetDevice(i)->GetObject<OpticalSpaceNetDevice>();
        if (!dev) continue;
        if (dev->getOpticalRole() == OPTICAL_TX) hasTx = true;
        if (dev->getOpticalRole() == OPTICAL_RX) hasRx = true;
    }
    NS_ABORT_MSG_IF(hasTx && hasRx,
        "OpticalCoordinator: node " << GetNode()->GetId()
        << " has both Tx and Rx OSNDs — mixed-role nodes are not supported.");
}

void OpticalCoordinator::StopApplication()
{
    for (auto& [dev, session] : m_activeSessions)
    {
        if (session.phase == SessionPhase::ACQUIRING && session.acquisitionLog)
            ns3::Simulator::Cancel(session.acquisitionLog->acquisitionEvent);

        if (session.activeLog && !session.activeLog->timeoutEvent.IsExpired())
            ns3::Simulator::Cancel(session.activeLog->timeoutEvent);
    }
    m_activeSessions.clear();
    m_pendingContacts.clear();

    for (auto& [remote, link] : m_links)
    {
        ns3::Simulator::Cancel(link.pacer);
        for (auto& [sent, inf] : link.inflight) ns3::Simulator::Cancel(inf.timeoutEvent);
    }
    m_links.clear();
}

void OpticalCoordinator::StartCommunication(uint32_t remoteId, double wavelength)
{
    if (Oracle::Enabled() && Oracle::Get().ageDiscard && Oracle::IsRepeater(GetNode()->GetId()))
        ns3::Simulator::ScheduleNow(&Oracle::SweepRepeater, GetNode()->GetId());   /* E4: plan changed */
    if(FindOsndByRemoteId(remoteId)) return; /* already have a session with this peer */

    auto dev = GetFreeOsnd(wavelength);
    if(!dev) {
        NS_LOG_INFO("OpticalCoordinator: no free OSND with wavelength " << wavelength
                    << " on node " << GetNode()->GetId() << " — queuing contact " << remoteId);
        m_pendingContacts.push_back({remoteId, wavelength});
        return;
    }

    ns3::Time acquisitionTime = dev->startTracking(remoteId);

    OsndSession session;
    session.phase    = SessionPhase::ACQUIRING;
    session.remoteId = remoteId;
    session.acquisitionLog = AcquisitionLog{
        ns3::Simulator::Schedule(
            acquisitionTime,
            &OpticalCoordinator::AcquisitionFinished,
            this,
            dev
        )
    };

    m_activeSessions[dev] = std::move(session);
}

void OpticalCoordinator::StopCommunication(uint32_t remoteId, double wavelength)
{
    if (Oracle::Enabled() && Oracle::Get().ageDiscard && Oracle::IsRepeater(GetNode()->GetId()))
        ns3::Simulator::ScheduleNow(&Oracle::SweepRepeater, GetNode()->GetId());   /* E4: plan changed */
    /* Remove from the pending queue if the contact window closed before we got an OSND */
    auto pit = std::find_if(m_pendingContacts.begin(), m_pendingContacts.end(),
        [remoteId, wavelength](const PendingContact& pc){
            return pc.remoteId == remoteId && pc.wavelength == wavelength;
        });
    if (pit != m_pendingContacts.end()) {
        NS_LOG_INFO("OpticalCoordinator: pending contact " << remoteId << " expired — removing from queue");
        m_pendingContacts.erase(pit);
    }

    auto dev = FindOsndByRemoteId(remoteId);
    if (!dev) return;

    auto& session = m_activeSessions[dev];

    if (session.phase == SessionPhase::ACQUIRING) {
        ns3::Simulator::Cancel(session.acquisitionLog->acquisitionEvent);
        dev->stopTracking();
        m_activeSessions.erase(dev);
        TryPromotePending();
        return;
    }

    if (session.phase == SessionPhase::ACTIVE) {
        dev->stopTracking();

        /* Phase 1 parallel mode: stop pacing; attempts in flight time out on their own timers and
         * heralded halves stay stored, so the device is free immediately. */
        if (m_parallel && dev->getOpticalRole() == OPTICAL_TX) {
            auto lit = m_links.find(remoteId);
            if (lit != m_links.end()) ns3::Simulator::Cancel(lit->second.pacer);
            m_activeSessions.erase(dev);
            TryPromotePending();
            return;
        }

        /* Rx-only devices never send qubits, so there is no in-flight herald to wait for */
        if (dev->getOpticalRole() == OPTICAL_RX) {
            m_activeSessions.erase(dev);
            TryPromotePending();
            return;
        }

        /* E4: a held session (gated or deferred) has no qubit in flight, nothing to drain. Keeping
         * it would occupy the device until the hold expires, possibly many passes later. */
        if (Oracle::Enabled() && session.activeLog && session.activeLog->held) {
            ns3::Simulator::Cancel(session.activeLog->timeoutEvent);
            m_activeSessions.erase(dev);
            TryPromotePending();
            return;
        }

        if (!session.activeLog->timeoutEvent.IsExpired()) {
            session.phase = SessionPhase::DRAINING;
        } else {
            /* timeout already fired — onTimeout already cleaned up memory */
            m_activeSessions.erase(dev);
            TryPromotePending();
        }
        return;
    }

    /* DRAINING: Tx contact ended before the in-flight herald arrived — nothing to do */
}

ns3::Ptr<OpticalSpaceNetDevice> OpticalCoordinator::FindOsndByRemoteId(uint32_t remoteId){
    for (auto& [dev, session] : m_activeSessions) {
        if (session.remoteId == remoteId) return dev;
    }
    return nullptr;
}

ns3::Ptr<OpticalSpaceNetDevice> OpticalCoordinator::GetFreeOsnd(double wavelength)
{
    uint32_t n = GetNode()->GetNDevices();
    for (uint32_t i = 0; i < n; i++) {
        auto dev = GetNode()->GetDevice(i)->GetObject<OpticalSpaceNetDevice>();
        if (dev
            && dev->getWavelength() == wavelength
            && m_activeSessions.find(dev) == m_activeSessions.end())
        {
            return dev;
        }
    }
    return nullptr;
}

void OpticalCoordinator::TryPromotePending()
{
    for (auto it = m_pendingContacts.begin(); it != m_pendingContacts.end(); ++it) {
        auto dev = GetFreeOsnd(it->wavelength);
        if (!dev) continue;

        NS_LOG_INFO("OpticalCoordinator: promoting pending contact " << it->remoteId
                    << " (wavelength=" << it->wavelength << ") on node " << GetNode()->GetId());
        uint32_t remoteId  = it->remoteId;
        double   wavelength = it->wavelength;
        m_pendingContacts.erase(it);
        StartCommunication(remoteId, wavelength);
        return; /* one OSND freed → one contact promoted */
    }
}

void OpticalCoordinator::AcquisitionFinished(ns3::Ptr<OpticalSpaceNetDevice> dev) {
    auto it = m_activeSessions.find(dev);
    if (it == m_activeSessions.end()) return;

    auto& session = it->second;
    session.acquisitionLog.reset();
    session.phase = SessionPhase::ACTIVE;

    /* Rx-only nodes do not run the stop-and-wait protocol — they just receive */
    if(dev->getOpticalRole() == OPTICAL_TX) {
        if (m_parallel) SchedulePace(session.remoteId);
        else            StopAndWait(dev);
    }
}

void OpticalCoordinator::injectActiveSession(ns3::Ptr<OpticalSpaceNetDevice> dev,
                                               uint32_t remoteId,
                                               uint64_t localParticleId,
                                               uint64_t remoteParticleId,
                                               QuantumState::BellPairType bellType)
{
    OsndSession session;
    session.phase    = SessionPhase::DRAINING;
    session.remoteId = remoteId;
    session.activeLog = ActiveLog{ localParticleId, remoteParticleId, bellType, ns3::EventId{} };
    m_activeSessions[dev] = std::move(session);
}

void OpticalCoordinator::StopAndWait(ns3::Ptr<OpticalSpaceNetDevice> dev)
{
    if (!Oracle::Enabled()) { DoAttempt(dev); return; }

    auto it = m_activeSessions.find(dev);
    if (it == m_activeSessions.end()) return;
    auto& session = it->second;
    const uint32_t self = GetNode()->GetId();

    /* E4 attempt decision. Prediction: attempt only if a pair born now can still be used. */
    const double gate = Oracle::AttemptGate(self, session.remoteId);
    if (gate > 0.0)
    {
        ActiveLog held{std::nullopt, std::nullopt, std::nullopt, ns3::EventId{}, true, true};
        if (std::isfinite(gate))
            held.timeoutEvent = ns3::Simulator::Schedule(
                ns3::Seconds(gate) - ns3::Simulator::Now(), &OpticalCoordinator::onHeldDue, this,
                session.remoteId, false);
        session.activeLog = held;
        return;
    }
    /* O_delta: the attempt decided now is executed delta later */
    const double d = Oracle::Get().delta[Oracle::ATTEMPT];
    if (d > 0.0)
    {
        session.activeLog = ActiveLog{std::nullopt, std::nullopt, std::nullopt,
            ns3::Simulator::Schedule(ns3::Seconds(d), &OpticalCoordinator::onHeldDue, this,
                                     session.remoteId, true), true};
        return;
    }
    DoAttempt(dev);
}

void OpticalCoordinator::RecheckHeld()
{
    std::vector<ns3::Ptr<OpticalSpaceNetDevice>> devs;
    for (auto& [dev, s] : m_activeSessions)
        if (s.phase == SessionPhase::ACTIVE && s.activeLog && s.activeLog->gated) devs.push_back(dev);
    /* pointer-keyed map: fix the order (by remote) so runs are deterministic */
    std::sort(devs.begin(), devs.end(), [this](const auto& x, const auto& y) {
        return m_activeSessions[x].remoteId < m_activeSessions[y].remoteId; });
    for (auto& dev : devs) {
        auto& session = m_activeSessions[dev];
        ns3::Simulator::Cancel(session.activeLog->timeoutEvent);
        session.activeLog.reset();
        StopAndWait(dev);
    }
}

void OpticalCoordinator::onHeldDue(uint32_t remoteId, bool deferred)
{
    auto dev = FindOsndByRemoteId(remoteId);
    if (!dev) return;
    auto& session = m_activeSessions[dev];
    if (session.phase == SessionPhase::DRAINING) {
        m_activeSessions.erase(dev);
        TryPromotePending();
        return;
    }
    session.activeLog.reset();
    if (deferred) DoAttempt(dev);
    else          StopAndWait(dev);
}

void OpticalCoordinator::DoAttempt(ns3::Ptr<OpticalSpaceNetDevice> dev)
{
    auto it = m_activeSessions.find(dev);
    if (it == m_activeSessions.end()) return;

    auto& session = it->second;

    /* E4: with oracle state latency the outcome of the attempt is known when the photon would
     * have arrived plus the return latency, not at the RTO (stack latency keeps the RTO). */
    ns3::Time rto = m_rto;
    if (Oracle::Enabled() && Oracle::Get().latency != Oracle::Latency::STACK)
    {
        const uint32_t self = GetNode()->GetId();
        const double back = Oracle::InfoLatency(session.remoteId, self);
        rto = ns3::Seconds(Oracle::Get().tau + Oracle::LightTime(self, session.remoteId, ns3::Simulator::Now())
                           + back + 10e-6);
        Oracle::LogDecision(self, Oracle::ATTEMPT, "attempt", back);
    }

    auto source = GetNode()->GetObject<EntanglementSource>();
    auto memory = GetNode()->GetObject<QuantumMemory>();

    auto [q1, q2] = source->randomBellPair();

    bool saved = memory->store_state(q1);

    if (!saved) {
        /* Memory full or store failed — discard both qubits and retry after RTO */
        if (Lifecycle::Enabled())
            Lifecycle::Event(GetNode()->GetId(), "birth_drop")
                .u64("pid", q1->GetParticleId()).u64("partner", q2->GetParticleId())
                .u64("remote", session.remoteId);
        q2.reset();
        session.activeLog = ActiveLog{
            std::nullopt, std::nullopt, std::nullopt,
            ns3::Simulator::Schedule(rto, &OpticalCoordinator::onTimeout, this, session.remoteId)
        };
        return;
    }

    QuantumState::BellPairType bellType =
        q1->GetBellType().value_or(QuantumState::BellPairType::PHI_PLUS);

    if (Lifecycle::Enabled())
        Lifecycle::Event(GetNode()->GetId(), "birth")
            .u64("pid", q1->GetParticleId()).u64("partner", q2->GetParticleId())
            .u64("remote", session.remoteId).dbl("f", q1->GetFidelity());

    dev->sendQubit(q2);

    session.activeLog = ActiveLog{
        q1->GetParticleId(),
        q2->GetParticleId(),
        bellType,
        ns3::Simulator::Schedule(rto, &OpticalCoordinator::onTimeout, this, session.remoteId)
    };
}

void OpticalCoordinator::onTimeout(uint32_t remoteId) {
    auto dev = FindOsndByRemoteId(remoteId);
    if (!dev) return;

    auto& session = m_activeSessions[dev];

    if (Lifecycle::Enabled() && !(session.activeLog && session.activeLog->held))
    {
        Lifecycle::Event e(GetNode()->GetId(), "timeout");
        e.u64("remote", remoteId);
        if (session.activeLog && session.activeLog->localParticleId.has_value())
            e.u64("pid", *session.activeLog->localParticleId);
    }

    /* Only remove from memory if a qubit was actually stored */
    if (session.activeLog->localParticleId.has_value()) {
        try {
            GetNode()->GetObject<QuantumMemory>()->remove_state(*session.activeLog->localParticleId);
        } catch (const std::runtime_error&) {
            /* Already discarded by the memory's coherence timer (coherence time shorter than RTO). */
            NS_LOG_INFO("OpticalCoordinator::onTimeout: particle " << *session.activeLog->localParticleId
                        << " already removed from memory.");
        }
    }

    if (session.phase == SessionPhase::DRAINING) {
        m_activeSessions.erase(dev);
        TryPromotePending();
    } else {
        session.activeLog.reset();
        StopAndWait(dev);
    }
}

void OpticalCoordinator::onSuccess(uint64_t retrieved_particle_id, uint32_t remoteId, uint64_t partner_hint) {
    if (m_parallel) { onParallelSuccess(retrieved_particle_id, remoteId, partner_hint); return; }

    auto dev = FindOsndByRemoteId(remoteId);
    if (!dev) return;

    auto& session = m_activeSessions[dev];

    if (!session.activeLog->remoteParticleId.has_value() ||
        *session.activeLog->remoteParticleId != retrieved_particle_id) return;

    ns3::Simulator::Cancel(session.activeLog->timeoutEvent);

    if (Lifecycle::Enabled())
        Lifecycle::Event(GetNode()->GetId(), "link_up")
            .u64("pid", *session.activeLog->localParticleId).u64("partner", retrieved_particle_id)
            .u64("remote", remoteId);

    ns3::Ipv4Address remoteIp = ns3::NodeList::GetNode(remoteId)
                                    ->GetObject<ns3::Ipv4>()
                                    ->GetAddress(1, 0).GetLocal();

    GetNode()->GetObject<QuantumLinkTracker>()->createEntry(
        *session.activeLog->localParticleId,
        retrieved_particle_id,
        remoteIp,
        *session.activeLog->bellType
    );

    if (session.phase == SessionPhase::DRAINING) {
        m_activeSessions.erase(dev);
        TryPromotePending();
    } else {
        session.activeLog.reset();
        StopAndWait(dev);
    }
}
/* ============================================================== Phase 1: parallel stop-and-wait */

void OpticalCoordinator::SetParallelMode(ns3::Time timeout, ns3::Time tau)
{
    NS_ABORT_MSG_IF(timeout <= ns3::Seconds(0) || tau <= ns3::Seconds(0),
                    "OpticalCoordinator::SetParallelMode: timeout and tau must be > 0");
    m_parallel = true;
    m_timeout  = timeout;
    m_tau      = tau;
}

std::size_t OpticalCoordinator::InflightCount(uint32_t remote_id) const
{
    auto it = m_links.find(remote_id);
    return it == m_links.end() ? 0 : it->second.inflight.size();
}

bool OpticalCoordinator::IsActiveWith(uint32_t remote_id)
{
    auto dev = FindOsndByRemoteId(remote_id);
    if (!dev || dev->getOpticalRole() != OPTICAL_TX) return false;
    auto it = m_activeSessions.find(dev);
    return it != m_activeSessions.end() && it->second.phase == SessionPhase::ACTIVE;
}

void OpticalCoordinator::OnSlotFreed(uint32_t tag)
{
    /* Called from inside QuantumMemory (possibly mid-swap): only schedule */
    if (m_parallel) SchedulePace(tag);
}

void OpticalCoordinator::SchedulePace(uint32_t remote_id)
{
    if (!IsActiveWith(remote_id)) return;
    auto& link = m_links[remote_id];
    if (link.pacer.IsRunning()) return;             /* idempotent: one pending tick per link */
    const ns3::Time now = ns3::Simulator::Now();
    const ns3::Time at  = std::max(now, link.last + m_tau);
    link.pacer = ns3::Simulator::Schedule(at - now, &OpticalCoordinator::Pace, this, remote_id);
}

void OpticalCoordinator::Pace(uint32_t remote_id)
{
    auto& link = m_links[remote_id];
    link.pacer = ns3::EventId();
    if (!IsActiveWith(remote_id)) return;

    auto memory = GetNode()->GetObject<QuantumMemory>();
    if (memory->PartitionFree(remote_id) <= 0) return;   /* window W = 0: OnSlotFreed resumes */

    ParallelAttempt(FindOsndByRemoteId(remote_id), remote_id);
    link.last  = ns3::Simulator::Now();
    link.pacer = ns3::Simulator::Schedule(m_tau, &OpticalCoordinator::Pace, this, remote_id);
}

void OpticalCoordinator::ParallelAttempt(ns3::Ptr<OpticalSpaceNetDevice> dev, uint32_t remote_id)
{
    auto source = GetNode()->GetObject<EntanglementSource>();
    auto memory = GetNode()->GetObject<QuantumMemory>();

    auto [q1, q2] = source->randomBellPair();

    if (!memory->store_state(q1, remote_id)) {
        /* storage-efficiency failure: no slot reserved, nothing sent */
        Phase1::Link(remote_id).birthDrop++;
        if (Lifecycle::PerAttempt())
            Lifecycle::Event(GetNode()->GetId(), "birth_drop")
                .u64("pid", q1->GetParticleId()).u64("partner", q2->GetParticleId())
                .u64("remote", remote_id);
        return;
    }

    const QuantumState::BellPairType bellType =
        q1->GetBellType().value_or(QuantumState::BellPairType::PHI_PLUS);
    const uint64_t sent_id = q2->GetParticleId();

    Phase1::Link(remote_id).attempts++;
    if (Lifecycle::PerAttempt())
        Lifecycle::Event(GetNode()->GetId(), "birth")
            .u64("pid", q1->GetParticleId()).u64("partner", sent_id)
            .u64("remote", remote_id).dbl("f", q1->GetFidelity())
            .u64("inflight", m_links[remote_id].inflight.size() + 1);

    m_links[remote_id].inflight[sent_id] = Inflight{
        q1->GetParticleId(), bellType,
        ns3::Simulator::Schedule(m_timeout, &OpticalCoordinator::onParallelTimeout, this, remote_id, sent_id),
        ns3::Simulator::Now()
    };

    dev->sendQubit(q2);
}

void OpticalCoordinator::onParallelTimeout(uint32_t remote_id, uint64_t sent_id)
{
    auto lit = m_links.find(remote_id);
    if (lit == m_links.end()) return;
    auto it = lit->second.inflight.find(sent_id);
    if (it == lit->second.inflight.end()) return;

    const uint64_t q1 = it->second.localParticleId;
    lit->second.inflight.erase(it);

    Phase1::Link(remote_id).timeouts++;
    if (Lifecycle::PerAttempt())
        Lifecycle::Event(GetNode()->GetId(), "timeout").u64("remote", remote_id).u64("pid", q1);

    /* Frees the slot (SlotFreed -> pacer) unless the memory already discarded it */
    auto memory = GetNode()->GetObject<QuantumMemory>();
    if (memory->contains(q1)) memory->remove_state(q1, "timeout");
}

void OpticalCoordinator::onParallelSuccess(uint64_t sent_id, uint32_t remote_id, uint64_t partner_hint)
{
    ns3::Ipv4Address remoteIp = ns3::NodeList::GetNode(remote_id)
                                    ->GetObject<ns3::Ipv4>()
                                    ->GetAddress(1, 0).GetLocal();

    ns3::Ptr<HeraldingProcessor> herald;
    ns3::Ptr<SwappingCoordinator> swapper;
    for (uint32_t i = 0; i < GetNode()->GetNApplications(); ++i) {
        if (!herald)  herald  = ns3::DynamicCast<HeraldingProcessor>(GetNode()->GetApplication(i));
        if (!swapper) swapper = ns3::DynamicCast<SwappingCoordinator>(GetNode()->GetApplication(i));
    }

    auto lit = m_links.find(remote_id);
    auto it  = lit == m_links.end() ? decltype(lit->second.inflight.end()){} : lit->second.inflight.find(sent_id);
    const bool known = lit != m_links.end() && it != lit->second.inflight.end();

    if (!known) {
        /* Late herald (plan 1.3): our half was already removed at the timeout. The remote holds an
         * unpaired half; free it with a discard herald instead of leaving it to decay. */
        Phase1::Link(remote_id).late++;
        if (Lifecycle::Enabled())
            Lifecycle::Event(GetNode()->GetId(), "late_herald")
                .u64("pid", partner_hint).u64("partner", sent_id).u64("remote", remote_id);
        if (herald) herald->SendDiscardHerald(remoteIp, partner_hint);
        return;
    }

    const Inflight inf = it->second;
    ns3::Simulator::Cancel(inf.timeoutEvent);
    lit->second.inflight.erase(it);

    auto memory = GetNode()->GetObject<QuantumMemory>();
    if (!memory->contains(inf.localParticleId)) {
        /* Our half decayed (discard threshold) while the herald was on its way */
        Phase1::Link(remote_id).linkLost++;
        if (Lifecycle::Enabled())
            Lifecycle::Event(GetNode()->GetId(), "link_lost")
                .u64("pid", inf.localParticleId).u64("partner", sent_id).u64("remote", remote_id);
        if (herald) herald->SendDiscardHerald(remoteIp, inf.localParticleId);
        return;
    }

    Phase1::Link(remote_id).linkUp++;
    if (Lifecycle::Enabled())
        Lifecycle::Event(GetNode()->GetId(), "link_up")
            .u64("pid", inf.localParticleId).u64("partner", sent_id).u64("remote", remote_id)
            .dbl("t_birth", inf.born.GetSeconds());

    GetNode()->GetObject<QuantumLinkTracker>()->createEntry(
        inf.localParticleId, sent_id, remoteIp, inf.bellType);

    /* Plan 1.5 / M5.1: swaps only on heralded links, triggered at herald arrival */
    if (swapper) swapper->AttemptSwap();
}
