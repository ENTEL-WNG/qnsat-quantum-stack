/***********************************************************************************************//**
 *  QuantumMemory — This class represents a Quantum Memory module.
 *  It extends the generic Memory, adapted to Qubit object storage.
 *  Extra variables and methods were added to represent quantum features in quantum memories (coherence time, retrieval_efficiency, storage_efficiency)
 *
 *  @class      ClassicalMemory
 *  @author     QNSat - Umberto Paganelli (UP), umberto.paganelli@estudiantat.upc.edu
 *  @date       2026-jun-01
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#ifndef __QUANTUMMEMORY_HPP__
#define __QUANTUMMEMORY_HPP__

#include "dss.hpp"
#include "Memory.hpp"
#include "QuantumSlot.hpp"
#include "Qubit.hpp"
#include "QuantumLinkTracker.hpp"
#include "Database.hpp"

#include "ns3/event-id.h"
#include "ns3/callback.h"
#include "ns3/traced-callback.h"
#include "ns3/type-id.h"

#include <vector>
#include <map>
#include <cstdint>
#include <memory>

enum class RemovalCause {
    USER_REQUEST,
    LOW_FIDELITY
};

class QuantumMemory : public Memory {

public:

    using RemovalCallback = ns3::Callback<void, std::uint64_t, RemovalCause>;

    /* Called by NS-3 whenever a new object joins this aggregate.
     * Schedules TryWireCallbacks() at time 0 so the wiring runs after all
     * siblings have been aggregated / installed on the node. */
    void NotifyNewAggregate() override;

    /* Costruttore aggiornato con l'efficienza di storage configurabile */
    QuantumMemory(
        int totalSlots,
        float coherence_time,
        float retrieval_efficiency,
        float storage_efficiency
    );

    static ns3::TypeId GetTypeId();
    bool store_state(std::shared_ptr<Qubit> particle);

    /* Phase 1 (plan 1.2): per-link partitions. A tagged store succeeds only while the tag's partition
     * has a free slot (quota set by SetPartition). Untagged stores and memories without partitions
     * behave exactly as before. Every slot release of a tagged slot fires the SlotFreed callback
     * with its tag (synchronously, from inside the memory: listeners must not call back into it). */
    static constexpr std::int64_t NO_TAG = -1;
    using SlotFreedCallback = ns3::Callback<void, std::uint32_t>;
    bool store_state(std::shared_ptr<Qubit> particle, std::uint32_t tag);
    void SetPartition(std::uint32_t tag, int quota);
    int  PartitionFree(std::uint32_t tag) const;   /* free slots of the tag's partition (and the pool) */
    int  PartitionUsed(std::uint32_t tag) const;
    void SetSlotFreedCallback(SlotFreedCallback cb) { m_slotFreed = cb; }
    /* Phase 1 (M10.3): visit every stored particle with its partition tag (NO_TAG if untagged) */
    template <typename F> void ForEachStored(F&& fn) const
    {
        for (size_t i = 0; i < slots.size(); ++i)
            if (!slots[i].is_empty()) fn(slots[i].get_particle(), slot_tag[i]);
    }

    std::shared_ptr<Qubit>
    retrieve_state(std::uint64_t particle_id);

    /* Remove a particle from memory without firing the removal trace.
     * Use this when you want to erase a qubit directly (not retrieve it for use)
     * and the caller will handle any necessary signalling itself. */
    std::shared_ptr<Qubit>
    remove_state(std::uint64_t particle_id);
    /* Same, with the lifecycle mem_out reason given (e.g. "discard_herald") */
    std::shared_ptr<Qubit>
    remove_state(std::uint64_t particle_id, const char* reason);

    /* Connect an additional listener to the removal trace.
     * Fires on LOW_FIDELITY discard and failed USER_REQUEST retrieval.
     * Multiple calls add listeners; they fire in connect order. */
    void SetRemovalCallback(RemovalCallback cb);

    std::vector<std::uint64_t> get_particle_ids() const;

    void reset() override;

    void RefreshParticle(std::uint64_t particle_id);

    /* Return the decayed fidelity a particle would have right now, without modifying any state.
     * Returns 1.0 if the particle is not currently stored (neutral value for minimum comparison). */
    double peek_particle_fidelity(std::uint64_t particle_id) const;

    /* E2 (journal) helpers */
    bool  contains(std::uint64_t particle_id) const;
    float GetCoherenceTime(void) const { return coherence_time; }

    /* B1* knob: fidelity at/below which a stored half is discarded (default 0.5). */
    void  SetDiscardThreshold(float thr) { discard_thresh = thr; }
    float GetDiscardThreshold(void) const { return discard_thresh; }

    /* E4 (journal) helpers */
    std::shared_ptr<Qubit> peek_particle(std::uint64_t particle_id) const;   /* nullptr if absent */
    /* Common consumer: removes a consumed end-to-end half (no herald, no removal trace). */
    void consume_state(std::uint64_t particle_id);
    /* Oracle discard: same path as the coherence timer (removal trace -> discard herald). */
    void discard_state(std::uint64_t particle_id, const char* reason);

private:

    std::vector<QuantumSlot> slots;

    std::vector<ns3::EventId> discard_events;

    /* Phase 1 partitions (see store_state(particle, tag)) */
    std::vector<std::int64_t> slot_tag;                 /* NO_TAG or the partition of each slot */
    std::map<std::uint32_t, int> part_quota, part_used;
    SlotFreedCallback m_slotFreed;
    bool store_state_impl(std::shared_ptr<Qubit> particle, std::int64_t tag);

    /* Single trace channel: all removal listeners connect here, fired in order.
     * Auto-wired: HeraldingProcessor fires first, then QuantumLinkTracker. */
    ns3::TracedCallback<std::uint64_t, RemovalCause> m_removalTrace;

    bool m_callbacksWired = false;

    /* Locates HeraldingProcessor (app list) and QuantumLinkTracker (aggregate)
     * on the owning node and connects both to m_removalTrace.
     * Idempotent — exits immediately if already wired or a sibling is absent. */
    void TryWireCallbacks();

    /* Adapter for QuantumLinkTracker::removeEntry.
     * MakeBoundCallback pre-binds tracker, yielding void(uint64_t, RemovalCause)
     * which matches the TracedCallback signature without modifying QLT. */
    static void EraseTrackerEntry(ns3::Ptr<QuantumLinkTracker> tracker,
                                  std::uint64_t particle_id,
                                  RemovalCause cause);

    float discard_thresh = 0.5f;

    /* E4: discard threshold for one particle (oracle age-aware rule, else discard_thresh) */
    double threshold_for(const std::shared_ptr<Qubit>& particle) const;

    /* Ora non è più hardcoded, viene inizializzata nel costruttore */
    const float storage_efficiency;

    const float coherence_time;

    const float retrieval_efficiency;

    ns3::Time compute_discard_delay(
        const std::shared_ptr<Qubit>& particle
    ) const;

    void schedule_discard_event(size_t slot_index);

    void handle_discard_event(std::uint64_t particle_id);

    /* E7: remove_state body; logs a mem_out lifecycle event with `reason` */
    std::shared_ptr<Qubit> remove_state_impl(std::uint64_t particle_id, const char* reason);
    void log_store(const char* ev, const std::shared_ptr<Qubit>& particle);

    /* E2: index of the slot holding particle_id, or slots.size() if absent */
    size_t find_slot(std::uint64_t particle_id) const;

    void emit_removal_event(
        const std::shared_ptr<Qubit>& particle,
        RemovalCause cause
    );

    void update_particle_fidelity(
        const std::shared_ptr<Qubit>& particle
    ) const;

    static int ValidateTotalSlots(int totalSlots);

    void recordStore(const std::shared_ptr<Qubit>& particle);
    void recordRemoval(std::uint64_t particle_id);
    std::string getStoreValue(const std::shared_ptr<Qubit>& particle);
    std::string getRemoveValue(std::uint64_t particle_id);
};

#endif /* __QUANTUMMEMORY_HPP__ */
