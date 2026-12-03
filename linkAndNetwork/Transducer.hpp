/***********************************************************************************************//**
 *  Transducer — NS-3 Object that bridges the optical channel and the quantum memory layer.
 *  Aggregated to a node together with QuantumMemory and QuantumLinkTracker.
 *
 *  On a successful qubit reception, ReceiveQubit():
 *    1. Applies the probability-of-success and fidelity-threshold gates.
 *    2. Stores the qubit in the node's QuantumMemory (reached via GetObject<>()).
 *    3. Fires m_successTrace:
 *         - 1st callback: QuantumLinkTracker::createEntry  (wired directly, signatures match).
 *         - 2nd callback: HeraldOnSuccess wrapper          (adapts to SendSuccessHerald).
 *         - 3rd callback: TriggerAttemptSwap wrapper       (calls AttemptSwap(); repeater nodes only).
 *
 *  The trace is wired automatically at simulation start via NotifyNewAggregate() +
 *  TryWireCallbacks(), following the same pattern as QuantumMemory.
 *
 *  @class      Transducer
 *  @author     QNSat - Paula Martínez Martínez (PMM), paula.martinez.martinez@estudiantat.upc.edu
 *  @date       2026-jun-05
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#ifndef __TRANSDUCER_HPP__
#define __TRANSDUCER_HPP__

#include "dss.hpp"
#include "Qubit.hpp"
#include "QuantumMemory.hpp"
// #include "QuantumContactsMatrix.hpp"  // Skipped, since other layers need their implementation
#include "QuantumLinkTracker.hpp"
#include "HeraldingProcessor.hpp"
#include "../swapping/SwappingCoordinator.hpp"

#include <ns3/object.h>
#include <ns3/ipv4-address.h>
#include <ns3/random-variable-stream.h>
#include <ns3/traced-callback.h>

#include <memory>

class Transducer : public ns3::Object
{
public:
    static ns3::TypeId GetTypeId();

    /* @param probabilitySuccess  Probability [0,1] that a flying qubit is absorbed.
     * @param fidelityThreshold   Minimum post-transmission fidelity; lower values are rejected. */
    Transducer(double probabilitySuccess, double fidelityThreshold);

    Transducer()                             = delete;
    Transducer(const Transducer&)            = delete;
    Transducer& operator=(const Transducer&) = delete;
    Transducer(Transducer&&)                 = delete;
    Transducer& operator=(Transducer&&)      = delete;

    /* Called by NS-3 when the object joins a node aggregate.
     * Schedules TryWireCallbacks() at time 0 so all siblings are present. */
    void NotifyNewAggregate() override;

    /* Attempt to receive a flying qubit into this node's QuantumMemory.
     * On success fires m_successTrace (QLT entry then success herald, in that order).
     * Returns false if the probability/fidelity gate rejects the qubit, the
     * QuantumMemory is full or absent, or the qubit state is not a Bell pair. */
    bool ReceiveQubit(std::shared_ptr<Qubit> flyingQubit, double disturbanceProbability);

    /* Expected fidelity after traversing a channel with the given disturbance probability. */
    double MeasureFidelity(double disturbanceProbability) const;

    void SetFidelityThreshold(double fidelityThreshold);

    /* Phase 1 (plan 1.1): conversion fidelity F_tr of the transducer, applied to the arriving half
     * as a depolarising map with Werner factor w_tr = (4 F_tr - 1)/3. F_tr = 1 (default) is the
     * identity and is skipped, so default runs are bit-identical. Non-legacy decay models only. */
    void   SetConversionFidelity(double fTr);
    double GetConversionFidelity() const { return m_conversionFidelity; }

private:
    double m_probabilitySuccess;
    double m_fidelityThreshold;
    double m_conversionFidelity{1.0};
    bool   m_callbacksWired;
    ns3::Ptr<ns3::UniformRandomVariable> m_rng;

    // QuantumContactsMatrix* m_contactMatrix; // Skipped, since other layers need their implementation

    /* Fired on successful qubit storage, in registration order:
     *   1. QuantumLinkTracker::createEntry  (direct — signatures match exactly).
     *   2. HeraldOnSuccess                  (wrapper — adapts to SendSuccessHerald).
     *   3. TriggerAttemptSwap               (wrapper — calls AttemptSwap(); only wired on
     *                                        repeater nodes that carry a SwappingCoordinator).
     * Signature: (local_particle_id, remote_particle_id, remote_ip, bell_type). */
    ns3::TracedCallback<uint64_t, uint64_t, ns3::Ipv4Address, QuantumState::BellPairType>
        m_successTrace;

    /* Locate QLT and HeraldingProcessor on the owning node and wire them to m_successTrace.
     * Also wires SwappingCoordinator if present (repeater nodes only). */
    void TryWireCallbacks();

    /* Wrapper: adapts m_successTrace's 4-argument signature to
     * HeraldingProcessor::SendSuccessHerald(Ipv4Address, uint64_t). */
    static void HeraldOnSuccess(ns3::Ptr<HeraldingProcessor> herald,
                                uint64_t                     local_id,
                                uint64_t                     remote_id,
                                ns3::Ipv4Address             remote_ip,
                                QuantumState::BellPairType   bell_type);

    /* Wrapper: adapts m_successTrace's 4-argument signature to
     * SwappingCoordinator::AttemptSwap() (no arguments). */
    static void TriggerAttemptSwap(ns3::Ptr<SwappingCoordinator> coordinator,
                                   uint64_t                      local_id,
                                   uint64_t                      remote_id,
                                   ns3::Ipv4Address              remote_ip,
                                   QuantumState::BellPairType    bell_type);
};

#endif /* __TRANSDUCER_HPP__ */
