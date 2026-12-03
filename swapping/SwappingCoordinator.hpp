 /***********************************************************************************************//**
 *  SwappingCoordinator — NS3-Application for quantum repeaters. Lives on each repeater node. 
 *  Performs entanglement swapping: picks two links to distinct remote nodes (if available),
 *  runs a Bell State Measurement, and heralds the outcome to the distant nodes.
 *
 *  @class      SwappingCoordinator
 *  @author     Anna C. Gravenhorst (ACG),  anna.caterina.gravenhorst@estudiantat.upc.edu
 *  @date       2026-jun-05
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#ifndef __SWAPPING_COORDINATOR_HPP__
#define __SWAPPING_COORDINATOR_HPP__

#include "QuantumLinkTracker.hpp"
#include "QuantumMemory.hpp"
#include "HeraldingProcessor.hpp"
#include "Qubit.hpp"
#include "QuantumState.hpp"
#include "Database.hpp"

#include <ns3/application.h>
#include <ns3/ipv4-address.h>
#include <ns3/random-variable-stream.h>
#include <sstream>

#include <memory>
#include <set>
#include <cstdint>

class SwappingCoordinator : public ns3::Application
{
public:
    static ns3::TypeId GetTypeId();

    // Entry point: attempts one entanglement swap on this repeater node.
    // Picks the two oldest links to distinct remote nodes, performs a BSM on the
    // retrieved qubits, and heralds the result to the two distant nodes.
    void AttemptSwap();

    void   SetBsmFidelityThreshold(double thr) { m_bsmFidelityThresh = thr; }
    double GetBsmFidelityThreshold(void) const { return m_bsmFidelityThresh; }
    /* Phase 1 (1.3): BSM success probability. The RNG stream is created only when eff < 1, so
     * default runs draw nothing and keep their stream assignment. */
    void   SetBsmEfficiency(double eff);
    double GetBsmEfficiency(void) const { return m_bsmEff; }
protected:
    void StartApplication() override {} /* event-driven; lifecycle managed by Transducer callback */
    void StopApplication()  override {} /* event-driven; lifecycle managed by Transducer callback */
private:
    // everything the coordinator needs about one half of the swap.
    // Captured from the QLT before any retrieve, since a failed retrieve erases
    // the QLT entry automatically.
    struct Candidate
    {
        uint32_t                   local_id;   // particle ID in this repeater 
        uint32_t                   remote_id;  // partner particle ID at the remote node 
        ns3::Ipv4Address           remote_ip;  // remote node IP
        QuantumState::BellPairType bell_type;  // Bell type of this original pair
        std::shared_ptr<Qubit>     qubit;      // filled only on a successful retrieve
    };

    // Locate the HeraldingProcessor in this node's application list
    ns3::Ptr<HeraldingProcessor> GetHeraldingProcessor() const;

    // pick the two oldest links to distinct remote nodes and capture
    // their data (IPs, remote IDs, Bell types)
    bool FindCandidatePair(ns3::Ptr<QuantumLinkTracker> qlt,
                           Candidate& first, Candidate& second) const;

    // Find the oldest link whose remote_ip differs from excluded_ip
    // Used to replace a candidate whose retrieve failed. Returns false if none found.
    bool FindReplacement(ns3::Ptr<QuantumLinkTracker> qlt,
                         const ns3::Ipv4Address& excluded_ip,
                         Candidate& out) const;

    // retrieve one candidate's qubit
    //   SUCCESS       -> fills cand.qubit, returns true
    //   LOW_FIDELITY  -> herald already sent, QLT already erased, returns false
    bool TryRetrieve(ns3::Ptr<QuantumMemory> qmem,
                 Candidate& cand) const;

    // Helper for the discard path: erases the QLT entry and heralds the partner.
    void DiscardHalf(ns3::Ptr<QuantumLinkTracker> qlt,
                     ns3::Ptr<HeraldingProcessor> herald,
                     const Candidate& cand) const;

    // Steps 3.5-6 of AttemptSwap on two retrieved halves (shared by the B1 and E4 paths)
    void ExecuteSwap(ns3::Ptr<QuantumLinkTracker> qlt, ns3::Ptr<HeraldingProcessor> herald,
                     Candidate& b, Candidate& c);

    // E4: candidate choice by request target and/or age-aware threshold, executed delta later
    void AttemptSwapPolicy(ns3::Ptr<QuantumLinkTracker> qlt, ns3::Ptr<QuantumMemory> qmem,
                           ns3::Ptr<HeraldingProcessor> herald);

    // E4 O_delta: local halves already committed to a swap that executes later
    std::set<uint64_t> m_committed;

    // BSM output fidelity threshold (B1* knob, default 0.5)
    double m_bsmFidelityThresh = 0.5;
    double m_bsmEff = 1.0;
    ns3::Ptr<ns3::UniformRandomVariable> m_bsmRng;

    friend class SwappingCoordinatorTestAccess; 
    void recordSwap(double fidelity,
                const ns3::Ipv4Address& nodeA_ip,
                const ns3::Ipv4Address& nodeD_ip);
};

#endif /* __SWAPPING_COORDINATOR_HPP__ */