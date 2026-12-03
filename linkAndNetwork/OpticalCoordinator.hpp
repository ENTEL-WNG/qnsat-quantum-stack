/***********************************************************************************************//**
 *  OpticalCoordinator — NS-3 Application that coordinates the OSNDs in the node on received ContactEvents (starts/stops flying qubit communication)
 *  Upon contact event, it starts pointing at the remote node and, if in Tx role, starts STOP&WAIT protocol 
 *  Current implementation does not support mixed Tx/Rx OSNDs in the same node
 *
 *  @class      OpticalCoordinator
 *  @author     QNSat - Pol Gálvez Casasus (PGC), pol.galvez.casasus@estudiantat.upc.edu
 *  @date       2026-jun-06
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#ifndef OPTICAL_COORDINATOR_HPP
#define OPTICAL_COORDINATOR_HPP

#include <ns3/application.h>
#include <ns3/nstime.h>
#include <map>
#include <unordered_map>
#include "QuantumLinkTracker.hpp"
#include "QuantumMemory.hpp"
#include "QuantumState.hpp"
#include "../networking/net_devices/OpticalSpaceNetDevice.hpp"

class OpticalCoordinator : public ns3::Application
{
public:
    OpticalCoordinator();
    OpticalCoordinator(const OpticalCoordinator&) = delete;
    OpticalCoordinator& operator=(const OpticalCoordinator&) = delete;
    OpticalCoordinator(OpticalCoordinator&&) = delete;
    OpticalCoordinator& operator=(OpticalCoordinator&&) = delete;
    ~OpticalCoordinator() override = default;

    static ns3::TypeId GetTypeId();

    void setRto(ns3::Time rto);

    /* S6: re-runs the attempt gate of every gate-held session now (plan refresh / nowcast change) */
    void RecheckHeld();

    /* On ContactEvent: finds a free OSND with matching wavelength, commands it to start pointing
     * to remote_id, and registers a new communication session with an acquisition timer. */
    void StartCommunication(uint32_t remote_id, double wavelength);

    /* On ContactEvent end: commands the OSND tracking remote_id to stop.
     * If ACQUIRING, cancels the acquisition timer; if ACTIVE and a qubit is in-flight, enters
     * DRAINING and waits for the herald before tearing down. */
    void StopCommunication(uint32_t remote_id, double wavelength);

    /* Test utility: injects a DRAINING session directly into the session table, bypassing
     * the full StartCommunication → AcquisitionFinished → StopAndWait flow.
     * Use in unit tests where the qubit pair is created manually and the contact event
     * lifecycle is not exercised. */
    void injectActiveSession(ns3::Ptr<OpticalSpaceNetDevice> dev,
                             uint32_t remoteId,
                             uint64_t localParticleId,
                             uint64_t remoteParticleId,
                             QuantumState::BellPairType bellType);

    // Triggered when success herald is received
    // Reads herald sourceNodeID and retrievedParticleID (q2) -> If it's the partner from our temporal log (q1, q2), cancels timeout event and saves QLT log
    // Phase 1: partner_hint = the sender's half (q1) carried by the herald; used by parallel mode only
    void onSuccess(uint64_t retrieved_particle_id, uint32_t remote_id, uint64_t partner_hint = 0);

    /* Phase 1 (plan 1.2): parallel stop-and-wait per memory slot, TX side. One attempt every tau
     * while the remote's memory partition (tag = remote node id) has a free slot; every attempt
     * reserves its slot at emission and has its own timeout. A success herald registers the link
     * (QLT entry) and triggers a swap; a herald after the timeout (late) is answered with a
     * discard herald so the remote frees its half. Legacy single-attempt mode is the default. */
    void SetParallelMode(ns3::Time timeout, ns3::Time tau);
    bool IsParallel() const { return m_parallel; }
    /* QuantumMemory SlotFreed listener (tag = remote node id): only schedules, never re-enters memory */
    void OnSlotFreed(uint32_t tag);
    std::size_t InflightCount(uint32_t remote_id) const;

protected:
    // ns3::Application lifecycle hooks
    void StartApplication() override;
    void StopApplication() override;

private:

    ns3::Time m_rto;

    /* Phase 1 parallel mode (see SetParallelMode) */
    bool      m_parallel = false;
    ns3::Time m_timeout;
    ns3::Time m_tau;
    struct Inflight {
        uint64_t                   localParticleId;   /* q1, stored in the remote's partition */
        QuantumState::BellPairType bellType;
        ns3::EventId               timeoutEvent;
        ns3::Time                  born;              /* photon emission (per-pair record, M10.1) */
    };
    /* Per remote, not per session: attempts in flight outlive the contact and time out on their own */
    struct ParallelLink {
        std::unordered_map<uint64_t, Inflight> inflight;   /* key: q2 (sent half) */
        ns3::EventId pacer;
        ns3::Time    last = ns3::Seconds(-1e9);
    };
    std::map<uint32_t, ParallelLink> m_links;
    bool IsActiveWith(uint32_t remote_id);
    void SchedulePace(uint32_t remote_id);
    void Pace(uint32_t remote_id);
    void ParallelAttempt(ns3::Ptr<OpticalSpaceNetDevice> dev, uint32_t remote_id);
    void onParallelTimeout(uint32_t remote_id, uint64_t sent_id);
    void onParallelSuccess(uint64_t sent_id, uint32_t remote_id, uint64_t partner_hint);

    // Communication phase
    enum class SessionPhase {
        ACQUIRING,
        ACTIVE,
        DRAINING   // optical link closed, but waiting for one last herald
    };

    // Log during acquistion, can be cancelled directly in StopCommunication()
    struct AcquisitionLog {
        ns3::EventId acquisitionEvent;
    };

    /* Temporal log of last sent pair (for when a communication is active or draining).
     * The particle fields are absent when the memory store failed and no qubit was sent. */
    struct ActiveLog {
        std::optional<uint64_t>                    localParticleId;
        std::optional<uint64_t>                    remoteParticleId;
        std::optional<QuantumState::BellPairType>  bellType;
        ns3::EventId                               timeoutEvent;
        bool                                       held = false;   /* E4: no qubit (gated / deferred) */
        bool                                       gated = false;  /* E4: held by the attempt gate */
    };

    // The per-OSND state held by the coordinator
    struct OsndSession {
        SessionPhase phase;
        uint32_t     remoteId;
        std::optional<AcquisitionLog> acquisitionLog; // present if ACQUIRING
        std::optional<ActiveLog>      activeLog;       // present if ACTIVE or DRAINING
    };

    /* A feasible contact that arrived when no OSND was available.
     * Kept until an OSND is freed or the contact window closes. */
    struct PendingContact {
        uint32_t remoteId;
        double   wavelength;
    };

    // List of active communication sessions, with OSND temporal logs (who are we tracking, what did we send...)
    std::unordered_map<ns3::Ptr<OpticalSpaceNetDevice>, OsndSession> m_activeSessions;

    /* Contacts that are still within their feasible window but could not be assigned an OSND yet. */
    std::vector<PendingContact> m_pendingContacts;

    // Returns Ptr to OSND that is currently pointing to remoteId
    ns3::Ptr<OpticalSpaceNetDevice> FindOsndByRemoteId(uint32_t remoteId);

    /* Returns a free (not in any active session) OSND whose wavelength matches the given value. */
    ns3::Ptr<OpticalSpaceNetDevice> GetFreeOsnd(double wavelength);

    /* Called whenever a session is fully torn down: tries to start a new session
     * for the oldest pending contact that now has a matching free OSND. */
    void TryPromotePending();

    // Method triggered upon acquisition stage finished
    void AcquisitionFinished(ns3::Ptr<OpticalSpaceNetDevice> dev);

    // Starts stop&wait protocol
    // Create Bell Pair -> save q1 to memory and a temporal (q1,q2,bell_type) log -> sends q2 -> starts timeout event
    // Triggered after any onTimeout or onSuccess event
    void StopAndWait(ns3::Ptr<OpticalSpaceNetDevice> dev);

    /* E4: body of one attempt (StopAndWait = decision, this = execution) */
    void DoAttempt(ns3::Ptr<OpticalSpaceNetDevice> dev);

    /* E4: a held (gated or delta-deferred) attempt is due */
    void onHeldDue(uint32_t remote_id, bool deferred);

    // Triggered when rto is over and no success herald is received
    // Removes from memory the previously saved local particle (q1), and erases temporal log (q1, q2)
    void onTimeout(uint32_t remote_id);
};

#endif /* OPTICAL_COORDINATOR_HPP */