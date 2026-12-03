/***********************************************************************************************//**
 *  Transducer implementation.
 *  @class      Transducer
 *  @author     QNSat - Paula Martínez Martínez (PMM), paula.martinez.martinez@estudiantat.upc.edu
 *  @date       2026-jun-05
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#include "Transducer.hpp"
#include "Lifecycle.hpp"

#include <ns3/log.h>
#include <stdexcept>
#include <ns3/simulator.h>
#include <ns3/node.h>

NS_LOG_COMPONENT_DEFINE("Transducer");

ns3::TypeId Transducer::GetTypeId()
{
    static ns3::TypeId tid = ns3::TypeId("Transducer")
        .SetParent<ns3::Object>()
        .SetGroupName("DSS");
    return tid;
}

Transducer::Transducer(double probabilitySuccess, double fidelityThreshold)
    : m_probabilitySuccess(probabilitySuccess)
    , m_fidelityThreshold(fidelityThreshold)
    , m_callbacksWired(false)
    , m_rng(ns3::CreateObject<ns3::UniformRandomVariable>())
{ }

// wiring

void Transducer::NotifyNewAggregate()
{
    ns3::Object::NotifyNewAggregate();
    if (!m_callbacksWired)
        ns3::Simulator::ScheduleNow(&Transducer::TryWireCallbacks, this);
}

void Transducer::TryWireCallbacks()
{
    if (m_callbacksWired) return;

    ns3::Ptr<ns3::Node> node = GetObject<ns3::Node>();
    if (!node) return;

    /* HeraldingProcessor is an Application — iterate the node's app list */
    ns3::Ptr<HeraldingProcessor> herald;
    for (uint32_t i = 0; i < node->GetNApplications(); ++i)
    {
        herald = ns3::DynamicCast<HeraldingProcessor>(node->GetApplication(i));
        if (herald) break;
    }

    /* QuantumLinkTracker is a plain Object — reachable via the aggregate */
    ns3::Ptr<QuantumLinkTracker> tracker = GetObject<QuantumLinkTracker>();

    if (!herald || !tracker)
    {
        NS_LOG_WARN("Transducer::TryWireCallbacks: siblings not yet available, skipping");
        return;
    }

    /* 1st: QLT entry created before the herald is sent.
     * createEntry(uint64_t, uint64_t, Ipv4Address, BellPairType) matches m_successTrace exactly. */
    m_successTrace.ConnectWithoutContext(
        ns3::MakeCallback(&QuantumLinkTracker::createEntry, tracker)
    );

    /* 2nd: success herald dispatched to the remote node.
     * HeraldOnSuccess adapts the 4-arg trace to SendSuccessHerald(Ipv4Address, uint64_t). */
    m_successTrace.ConnectWithoutContext(
        ns3::MakeBoundCallback(&Transducer::HeraldOnSuccess, herald)
    );

    /* 3rd (optional): trigger entanglement swapping on repeater nodes only.
     * End-nodes do not carry a SwappingCoordinator, so the search may come up empty. */
    ns3::Ptr<SwappingCoordinator> swapper;
    for (uint32_t i = 0; i < node->GetNApplications(); ++i)
    {
        swapper = ns3::DynamicCast<SwappingCoordinator>(node->GetApplication(i));
        if (swapper) break;
    }

    if (swapper)
    {
        m_successTrace.ConnectWithoutContext(
            ns3::MakeBoundCallback(&Transducer::TriggerAttemptSwap, swapper)
        );
        NS_LOG_INFO("Transducer: success trace also wired to SwappingCoordinator");
    }

    m_callbacksWired = true;
    NS_LOG_INFO("Transducer: success trace wired to QuantumLinkTracker and HeraldingProcessor");
}

// reception
bool Transducer::ReceiveQubit(std::shared_ptr<Qubit> flyingQubit, double disturbanceProbability)
{
    if (!flyingQubit)
    {
        NS_LOG_WARN("Transducer::ReceiveQubit: null qubit");
        return false;
    }

    /* Probability and fidelity gates */
    const double randomValue = m_rng->GetValue(0.0, 1.0);
    const double fidelity    = MeasureFidelity(disturbanceProbability);

    if (randomValue > m_probabilitySuccess || fidelity < m_fidelityThreshold)
        return false;

    /* IsMaximallyEntangled() must be checked before GetPartner(): GetPartner()
     * throws on single-qubit states, while IsMaximallyEntangled() safely returns
     * false for any non-Bell or non-2-qubit state. */
    if (!flyingQubit->IsMaximallyEntangled())
    {
        NS_LOG_WARN("Transducer::ReceiveQubit: qubit is not in a maximally entangled (Bell) state");
        return false;
    }

    /* Capture remote info from the partner before any state mutation.
     * The partner's node ID still points to the remote node at this stage. */
    std::shared_ptr<Qubit> partner;
    try {
        partner = flyingQubit->GetPartner();
    } catch (const std::runtime_error& e) {
        /* The source already removed its half (discard or timeout) while this photon was in
         * flight: nothing can herald the pair, so the photon is lost. Any other error stands. */
        if (std::string(e.what()) != "Partner qubit has been destroyed") throw;
        if (Lifecycle::Enabled())
            Lifecycle::Event(GetObject<ns3::Node>() ? GetObject<ns3::Node>()->GetId() : 0, "orphan_photon").u64("pid", flyingQubit->GetParticleId());
        return false;
    }

    const auto bell_opt = flyingQubit->GetBellType();

    const uint64_t         local_id  = flyingQubit->GetParticleId();
    const uint64_t         remote_id = partner->GetParticleId();
    const ns3::Ipv4Address remote_ip = partner->GetNodeIPAddress();

    /* Update qubit fidelity to reflect channel disturbance */
    if (QNoise::Legacy())
        flyingQubit->SetFidelity(fidelity, false);  // Sets fidelity (not forcefully - peeks all other particle fidelities and sets minimum)
    else
    {
        /* E2: bring the pair up to date (the local half at the source has been decaying while
         * this one was in flight), then compose the channel as a depolarising map on this half. */
        auto st = flyingQubit->GetQuantumState();
        st->ApplyPendingDecay();
        QNoise::Pauli p = st->GetPauli();
        QNoise::Depolarise(p, fidelity);
        if (m_conversionFidelity < 1.0)
            QNoise::Depolarise(p, m_conversionFidelity);   /* plan 1.1: w_tr = (4 F_tr - 1)/3 */
        st->SetPauli(p);
    }

    /* Store in QuantumMemory (resolved through the node aggregate) */
    ns3::Ptr<QuantumMemory> qm = GetObject<QuantumMemory>();
    if (!qm)
    {
        NS_LOG_WARN("Transducer::ReceiveQubit: QuantumMemory not found on aggregate");
        return false;
    }

    // m_contactMatrix->addLink(partner->GetNode()->GetId(), flyingQubit->GetNode()->GetId(),
    //                          remote_id, local_id);  // Skipped, since other layers need their implementation

    if (!qm->store_state(flyingQubit))
        return false;

    /* Fire trace: QLT entry created first, then success herald */
    m_successTrace(local_id, remote_id, remote_ip, bell_opt.value());
    return true;
}

void Transducer::SetConversionFidelity(double fTr)
{
    if (fTr < 0.25 || fTr > 1.0)
        throw std::invalid_argument("Transducer: conversion fidelity must be in [0.25, 1]");
    m_conversionFidelity = fTr;
}

// helpers
double Transducer::MeasureFidelity(double disturbanceProbability) const
{
    return 1.0 - (3.0 / 4.0) * disturbanceProbability;
}

void Transducer::SetFidelityThreshold(double fidelityThreshold)
{
    m_fidelityThreshold = fidelityThreshold;
}

void Transducer::HeraldOnSuccess(ns3::Ptr<HeraldingProcessor> herald,
                                  uint64_t                     local_id,
                                  uint64_t                     remote_id,
                                  ns3::Ipv4Address             remote_ip,
                                  QuantumState::BellPairType   /* bell_type */)
{
    herald->SendSuccessHerald(remote_ip, local_id, remote_id);   /* partner sent only in Phase 1 parallel mode */
}

void Transducer::TriggerAttemptSwap(ns3::Ptr<SwappingCoordinator> coordinator,
                                     uint64_t                      /* local_id */,
                                     uint64_t                      /* remote_id */,
                                     ns3::Ipv4Address              /* remote_ip */,
                                     QuantumState::BellPairType    /* bell_type */)
{
    coordinator->AttemptSwap();
}
