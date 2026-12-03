/***********************************************************************************************//**
 *  QuantumMemory implementation.
 *  @class      QuantumMemory
 *  @author     QNSat - Umberto Paganelli (UP), umberto.paganelli@estudiantat.upc.edu
 *  @date       2026-jun-01
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#include "QuantumMemory.hpp"
#include "HeraldingProcessor.hpp"
#include "ns3/simulator.h"
#include "ns3/log.h"
#include "ns3/node.h"
#include "ns3/random-variable-stream.h"
#include "Database.hpp"
#include "Lifecycle.hpp"
#include "Oracle.hpp"
#include "Phase1.hpp"

#include <stdexcept>
#include <algorithm>
#include <cstring>
#include <cmath>
#include <cstdlib>

NS_LOG_COMPONENT_DEFINE("QuantumMemory");

static float RANDOM()
{
    static ns3::Ptr<ns3::UniformRandomVariable> uv = ns3::CreateObject<ns3::UniformRandomVariable>();
    return static_cast<float>(uv->GetValue(0.0, 1.0));
}

ns3::TypeId QuantumMemory::GetTypeId()
{
    static ns3::TypeId tid = ns3::TypeId("QuantumMemory")
        .SetParent<Memory>()
        .SetGroupName("DSS");
    return tid;
}

int QuantumMemory::ValidateTotalSlots(int totalSlots)
{
    if (totalSlots <= 0)
        throw std::invalid_argument("total_slots must be > 0");
    return totalSlots;
}

// Inizializzazione corretta seguendo rigorosamente l'ordine di dichiarazione delle variabili
QuantumMemory::QuantumMemory(
    int totalSlots,
    float coherence_time,
    float retrieval_efficiency,
    float storage_efficiency
)
: Memory(ValidateTotalSlots(totalSlots)),
  slots(totalSlots),
  discard_events(totalSlots),
  slot_tag(totalSlots, NO_TAG),
  storage_efficiency(storage_efficiency),
  coherence_time(coherence_time),
  retrieval_efficiency(retrieval_efficiency)
{
    if (coherence_time <= 0.0f)
        throw std::invalid_argument("coherence_time must be > 0");

    if (retrieval_efficiency < 0.0f || retrieval_efficiency > 1.0f)
        throw std::invalid_argument("retrieval_efficiency must be between 0 and 1");

    if (storage_efficiency < 0.0f || storage_efficiency > 1.0f)
        throw std::invalid_argument("storage_efficiency must be between 0 and 1");

    available_slots = slots.size();
}

bool QuantumMemory::store_state(std::shared_ptr<Qubit> particle)
{
    return store_state_impl(std::move(particle), NO_TAG);
}

bool QuantumMemory::store_state(std::shared_ptr<Qubit> particle, std::uint32_t tag)
{
    return store_state_impl(std::move(particle), static_cast<std::int64_t>(tag));
}

void QuantumMemory::SetPartition(std::uint32_t tag, int quota)
{
    if (quota <= 0) throw std::invalid_argument("partition quota must be > 0");
    part_quota[tag] = quota;
    part_used.emplace(tag, 0);
}

int QuantumMemory::PartitionUsed(std::uint32_t tag) const
{
    auto it = part_used.find(tag);
    return it == part_used.end() ? 0 : it->second;
}

int QuantumMemory::PartitionFree(std::uint32_t tag) const
{
    const int pool = static_cast<int>(available_slots);
    auto q = part_quota.find(tag);
    if (q == part_quota.end()) return pool;
    return std::max(0, std::min(pool, q->second - PartitionUsed(tag)));
}

bool QuantumMemory::store_state_impl(std::shared_ptr<Qubit> particle, std::int64_t tag)
{
    if (!particle)
        throw std::invalid_argument("null particle");

    const bool partitioned = tag != NO_TAG && part_quota.count(static_cast<std::uint32_t>(tag));
    if (!has_available_slots() || (partitioned && PartitionFree(static_cast<std::uint32_t>(tag)) <= 0))
    {
        if (!partitioned && getNode()) Phase1::Link(getNode()->GetId()).groundFull++;
        if (Lifecycle::Verbose()) log_store("mem_store_fail", particle);
        return false;
    }

    float r = RANDOM();
    if (r > storage_efficiency)
    {
        if (Lifecycle::Verbose()) log_store("mem_store_fail", particle);
        return false;
    }

    for (size_t i = 0; i < slots.size(); ++i)
    {
        if (slots[i].is_empty())
        {
            slots[i].set_particle(particle);
            slots[i].set_time(ns3::Simulator::Now());
            particle->Touch();

            available_slots--;
            slot_tag[i] = partitioned ? tag : NO_TAG;
            if (partitioned) part_used[static_cast<std::uint32_t>(tag)]++;

            schedule_discard_event(i);
            recordStore(particle);
            if (Lifecycle::Verbose() || !partitioned) log_store("mem_store", particle);
            if (Oracle::Enabled() && getNode() && Oracle::IsRepeater(getNode()->GetId()))
            {
                /* E4: repeater holdings, as other nodes will learn them with latency */
                const uint32_t self = getNode()->GetId();
                uint32_t remote = self;
                if (auto st = particle->GetQuantumState())
                    for (const auto& [id, weak] : st->GetParticleList())
                        if (id != particle->GetParticleId())
                            if (auto q = weak.lock()) if (q->GetNode()) remote = q->GetNode()->GetId();
                Oracle::RegistryStore(self, particle->GetParticleId(), remote,
                                      Oracle::W(peek_particle_fidelity(particle->GetParticleId())),
                                      ns3::Simulator::Now().GetSeconds());
                if (Oracle::Get().ageDiscard)
                    ns3::Simulator::ScheduleNow(&Oracle::SweepRepeater, self);
            }
            return true;
        }
    }

    return false;
}

std::shared_ptr<Qubit> QuantumMemory::retrieve_state(std::uint64_t particle_id)
{
    size_t idx = slots.size();

    for (size_t i = 0; i < slots.size(); ++i)
    {
        if (!slots[i].is_empty() &&
            slots[i].get_particle()->GetParticleId() == particle_id)
        {
            idx = i;
            break;
        }
    }

    if (idx == slots.size())
        throw std::runtime_error("Particle not found");

    auto p = slots[idx].get_particle();

    update_particle_fidelity(p);

    if (p->GetFidelity() <= threshold_for(p))
    {
        auto discarded = remove_state_impl(particle_id, "retrieve_lowF");
        emit_removal_event(discarded, RemovalCause::LOW_FIDELITY);
        return nullptr;
    }

    /* The retrieval-efficiency draw happens after removal; the lifecycle reason is decided by
     * peeking at the draw order without changing it: remove first (no RNG use), then draw. */
    float r;
    std::shared_ptr<Qubit> out;
    if (Lifecycle::Enabled())
    {
        const size_t i = find_slot(particle_id);
        const ns3::Time stored_at = slots[i].get_time();
        out = remove_state_impl(particle_id, nullptr);
        r = RANDOM();
        Lifecycle::Event(getNode() ? getNode()->GetId() : 0, "mem_out")
            .u64("pid", particle_id)
            .str("reason", r > retrieval_efficiency ? "retrieve_fail" : "retrieve")
            .dbl("f", out->GetFidelity())
            .dbl("age", (ns3::Simulator::Now() - stored_at).GetSeconds())
            .u64("occ", slots.size() - available_slots);
    }
    else
    {
        out = remove_state(particle_id);
        r = RANDOM();
    }

    if (r > retrieval_efficiency)
    {
        emit_removal_event(out, RemovalCause::USER_REQUEST);
        return nullptr;
    }

    return out;
}

std::shared_ptr<Qubit> QuantumMemory::remove_state(std::uint64_t particle_id)
{
    return remove_state_impl(particle_id, "remove");
}

std::shared_ptr<Qubit> QuantumMemory::remove_state(std::uint64_t particle_id, const char* reason)
{
    return remove_state_impl(particle_id, reason);
}

std::shared_ptr<Qubit> QuantumMemory::remove_state_impl(std::uint64_t particle_id, const char* reason)
{
    for (size_t i = 0; i < slots.size(); ++i)
    {
        if (slots[i].is_empty())
            continue;

        auto p = slots[i].get_particle();

        if (!p || p->GetParticleId() != particle_id)
            continue;

        if (discard_events[i].IsRunning())
            discard_events[i].Cancel();

        discard_events[i] = ns3::EventId();

        update_particle_fidelity(p);

        const ns3::Time stored_at = slots[i].get_time();

        auto out = slots[i].retrieve_particle();

        available_slots++;
        const std::int64_t freed_tag = slot_tag[i];
        slot_tag[i] = NO_TAG;
        if (freed_tag != NO_TAG) part_used[static_cast<std::uint32_t>(freed_tag)]--;

        if (Oracle::Enabled() && getNode() && Oracle::IsRepeater(getNode()->GetId()))
            Oracle::RegistryRemove(getNode()->GetId(), particle_id, ns3::Simulator::Now().GetSeconds());
        if (Oracle::Requests().enabled && getNode() && !Oracle::IsRepeater(getNode()->GetId()))
            Oracle::NoteGone(getNode()->GetId(), particle_id, ns3::Simulator::Now().GetSeconds());

        if (reason && Lifecycle::Enabled() && (Lifecycle::Verbose() || std::strcmp(reason, "timeout") != 0))
            Lifecycle::Event(getNode() ? getNode()->GetId() : 0, "mem_out")
                .u64("pid", particle_id)
                .str("reason", reason)
                .dbl("f", out->GetFidelity())
                .dbl("age", (ns3::Simulator::Now() - stored_at).GetSeconds())
                .u64("occ", slots.size() - available_slots);

        if (freed_tag != NO_TAG && !m_slotFreed.IsNull())
            m_slotFreed(static_cast<std::uint32_t>(freed_tag));

        return out;
    }

    throw std::runtime_error("Particle not found");
}

void QuantumMemory::emit_removal_event(
    const std::shared_ptr<Qubit>& particle,
    RemovalCause cause
)
{
    if (!particle) return;
    recordRemoval(particle->GetParticleId());

    /* Fire all connected listeners in connect order:
     * 1. HeraldingProcessor::OnDiscardedParticle (reads QLT to resolve partner IP)
     * 2. EraseTrackerEntry -> QuantumLinkTracker::removeEntry (QLT still valid at step 1) */
    m_removalTrace(particle->GetParticleId(), cause);
}

void QuantumMemory::NotifyNewAggregate()
{
    Memory::NotifyNewAggregate();

    if (!m_callbacksWired)
        ns3::Simulator::ScheduleNow(&QuantumMemory::TryWireCallbacks, this);
}

/* When all objects are on the node, wire HeraldingProcessor (1st) and QLT (2nd) */
void QuantumMemory::TryWireCallbacks()
{
    if (m_callbacksWired) return;

    ns3::Ptr<ns3::Node> node = GetObject<ns3::Node>();
    if (!node) return;

    /* HeraldingProcessor is an Application — look it up via the node's app list */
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
        NS_LOG_WARN("QuantumMemory::TryWireCallbacks: siblings not yet available, skipping");
        return;
    }

    /* 1st: herald reads QLT before the entry is erased */
    m_removalTrace.ConnectWithoutContext(
        ns3::MakeCallback(&HeraldingProcessor::OnDiscardedParticle, herald)
    );

    /* 2nd: EraseTrackerEntry adapts removeEntry's signature to void(uint64_t, RemovalCause),
     * since callback expects a void and removeEntry returns a link log.
     * MakeBoundCallback pre-binds tracker as the first argument. */
    m_removalTrace.ConnectWithoutContext(
        ns3::MakeBoundCallback(&QuantumMemory::EraseTrackerEntry, tracker)
    );

    m_callbacksWired = true;
    NS_LOG_INFO("QuantumMemory: removal trace auto-wired to node siblings");
}

void QuantumMemory::EraseTrackerEntry(ns3::Ptr<QuantumLinkTracker> tracker,
                                       std::uint64_t particle_id,
                                       RemovalCause /*cause*/)
{
    uint32_t id = static_cast<uint32_t>(particle_id);
    if (tracker->hasEntry(id))
        tracker->removeEntry(id);
}

std::vector<std::uint64_t> QuantumMemory::get_particle_ids() const
{
    std::vector<std::uint64_t> ids;

    for (const auto& s : slots)
    {
        if (!s.is_empty())
        {
            auto p = s.get_particle();
            if (p)
                ids.push_back(p->GetParticleId());
        }
    }

    return ids;
}

void QuantumMemory::reset()
{
    for (size_t i = 0; i < slots.size(); ++i)
    {
        if (discard_events[i].IsRunning())
            discard_events[i].Cancel();

        discard_events[i] = ns3::EventId();
        slots[i].reset();
        slot_tag[i] = NO_TAG;
    }

    for (auto& [tag, used] : part_used) used = 0;
    available_slots = slots.size();
}

void QuantumMemory::update_particle_fidelity(
    const std::shared_ptr<Qubit>& particle
) const
{
    if (!particle) return;

    if (!QNoise::Legacy())
    {
        /* E2: decay every stored half of the pair by its own elapsed time */
        particle->GetQuantumState()->ApplyPendingDecay();
        return;
    }

    ns3::Time now = ns3::Simulator::Now();
    double dt = (now - particle->GetLastUpdateTime()).GetSeconds();

    double f = particle->GetFidelity();
    double nf = f * std::exp(-dt / coherence_time);

    if (nf < 0.0) nf = 0.0;

    particle->SetFidelity(nf, false); // Sets fidelity (not forcefully - peeks all other particle fidelities and sets minimum)
}

double QuantumMemory::peek_particle_fidelity(std::uint64_t particle_id) const
{
    for (const auto& s : slots)
    {
        if (s.is_empty()) continue;

        auto p = s.get_particle();
        if (!p || p->GetParticleId() != particle_id) continue;

        if (!QNoise::Legacy())
            return p->GetQuantumState()->PeekDecayedPauli()[QNoise::I];

        double dt = (ns3::Simulator::Now() - p->GetLastUpdateTime()).GetSeconds();
        double nf = p->GetFidelity() * std::exp(-dt / coherence_time);
        return nf < 0.0 ? 0.0 : nf;
    }

    return 1.0;
}

ns3::Time QuantumMemory::compute_discard_delay(
    const std::shared_ptr<Qubit>& particle
) const
{
    if (!QNoise::Legacy())
    {
        /* E2: time until the pair (all stored halves decaying) reaches the threshold */
        auto st = particle->GetQuantumState();
        double t = QNoise::TimeToThreshold(st->PeekDecayedPauli(), st->StoredDecayRate(), threshold_for(particle));
        if (!std::isfinite(t)) return ns3::Time::Max();
        return ns3::Seconds(t);
    }

    double f = particle->GetFidelity();

    if (f <= discard_thresh)
        return ns3::Seconds(0.0);

    double delay = -coherence_time * std::log(discard_thresh / f);

    if (delay < 0.0)
        delay = 0.0;

    return ns3::Seconds(delay);
}

void QuantumMemory::schedule_discard_event(size_t slot_index)
{
    if (slots[slot_index].is_empty())
        return;

    auto p = slots[slot_index].get_particle();
    auto pid = p->GetParticleId();

    if (discard_events[slot_index].IsRunning())
    {
        discard_events[slot_index].Cancel();
    }

    const ns3::Time delay = compute_discard_delay(p);
    if (delay == ns3::Time::Max())
    {
        discard_events[slot_index] = ns3::EventId();   /* E2: asymptote above threshold */
        return;
    }

    discard_events[slot_index] = ns3::Simulator::Schedule(
        delay,
        [this, pid]() {
            if (!QNoise::Legacy())
            {
                /* E2: the decay rate may have dropped since scheduling (e.g. the partner half
                 * left its memory); re-check the true fidelity and reschedule if still above. */
                size_t i = find_slot(pid);
                if (i == slots.size()) return;
                /* Remaining time to threshold; an event fired a few ns early by ns-3's time
                 * rounding (sub-us remainder) is a discard, not a reschedule: rescheduling a
                 * remainder that rounds to 0 ns would re-fire at the same instant forever. */
                auto st = slots[i].get_particle()->GetQuantumState();
                const double remaining = QNoise::TimeToThreshold(
                    st->PeekDecayedPauli(), st->StoredDecayRate(), threshold_for(slots[i].get_particle()));
                if (remaining >= 1e-6)
                {
                    discard_events[i] = ns3::EventId();
                    schedule_discard_event(i);
                    return;
                }
            }
            /* E4 O_delta (discard class): the decision taken now takes effect delta later */
            if (Oracle::Enabled() && Oracle::Get().delta[Oracle::DISCARD] > 0.0)
            {
                const size_t i = find_slot(pid);
                if (i != slots.size()) discard_events[i] = ns3::EventId();
                Oracle::Defer(Oracle::DISCARD, [this, pid]() {
                    if (!contains(pid)) return;
                    auto discarded = remove_state_impl(pid, "discard_lowF");
                    emit_removal_event(discarded, RemovalCause::LOW_FIDELITY);
                });
                return;
            }
            try {
                auto discarded = remove_state_impl(pid, "discard_lowF");
                emit_removal_event(discarded, RemovalCause::LOW_FIDELITY);
            } catch (...) {}
        }
    );
}

double QuantumMemory::threshold_for(const std::shared_ptr<Qubit>& particle) const
{
    if (Oracle::Enabled() && Oracle::Get().ageDiscard && getNode())
    {
        const double t = Oracle::DiscardThreshold(getNode()->GetId(), particle);
        if (!std::isnan(t)) return t;
    }
    return discard_thresh;
}

std::shared_ptr<Qubit> QuantumMemory::peek_particle(std::uint64_t particle_id) const
{
    const size_t i = find_slot(particle_id);
    return i == slots.size() ? nullptr : slots[i].get_particle();
}

void QuantumMemory::consume_state(std::uint64_t particle_id)
{
    remove_state_impl(particle_id, "consume");
}

void QuantumMemory::discard_state(std::uint64_t particle_id, const char* reason)
{
    auto discarded = remove_state_impl(particle_id, reason);
    emit_removal_event(discarded, RemovalCause::LOW_FIDELITY);
}

void QuantumMemory::log_store(const char* ev, const std::shared_ptr<Qubit>& particle)
{
    if (!Lifecycle::Enabled()) return;
    Lifecycle::Event e(getNode() ? getNode()->GetId() : 0, ev);
    e.u64("pid", particle->GetParticleId())
     .dbl("f", contains(particle->GetParticleId()) ? peek_particle_fidelity(particle->GetParticleId())
                                                    : particle->GetFidelity())
     .u64("occ", slots.size() - available_slots)
     .u64("slots", slots.size());
}

bool QuantumMemory::contains(std::uint64_t particle_id) const
{
    return find_slot(particle_id) != slots.size();
}

size_t QuantumMemory::find_slot(std::uint64_t particle_id) const
{
    for (size_t i = 0; i < slots.size(); ++i)
    {
        if (slots[i].is_empty()) continue;
        auto p = slots[i].get_particle();
        if (p && p->GetParticleId() == particle_id) return i;
    }
    return slots.size();
}

void QuantumMemory::RefreshParticle(std::uint64_t particle_id)
{
    for (size_t i = 0; i < slots.size(); ++i)
    {
        auto& s = slots[i];

        if (!s.is_empty() &&
            s.get_particle()->GetParticleId() == particle_id)
        {
            update_particle_fidelity(s.get_particle());
            schedule_discard_event(i);
            return;
        }
    }

    throw std::runtime_error("Particle not found");
}

void QuantumMemory::SetRemovalCallback(RemovalCallback cb)
{
    m_removalTrace.ConnectWithoutContext(cb);
}

void QuantumMemory::recordStore(const std::shared_ptr<Qubit>& particle)
{
    auto node = getNode();
    if (!node) return;

    std::string value = getStoreValue(particle);
    std::string agent = std::to_string(node->GetId()) + ".quantum_memory";
    Database::get().storeKeyValue(agent, "qubit_stored", value);
}


void QuantumMemory::recordRemoval(std::uint64_t particle_id)
{
    auto node = getNode();  
    if (!node) return;

    std::string value = getRemoveValue(particle_id);
    std::string agent = std::to_string(node->GetId()) + ".quantum_memory";
    Database::get().storeKeyValue(agent, "qubit_removed", value);
}

std::string QuantumMemory::getRemoveValue(std::uint64_t particle_id)
{
    rapidjson::StringBuffer str_buf;
    rapidjson::Writer<rapidjson::StringBuffer> writer(str_buf);
    writer.StartObject();
    writer.Key("event");
    std::string msg = "qubit " + std::to_string(particle_id) + " removed";
    writer.String(msg.c_str());
    writer.EndObject();

    return str_buf.GetString();
}

std::string QuantumMemory::getStoreValue(const std::shared_ptr<Qubit>& particle)
{
    rapidjson::StringBuffer str_buf;
    rapidjson::Writer<rapidjson::StringBuffer> writer(str_buf);
    writer.StartObject();
    writer.Key("event");
    writer.String("qubit recorded");
    writer.Key("fidelity");
    writer.Double(static_cast<double>(particle->GetFidelity()));
    writer.EndObject();

    return str_buf.GetString();
}
