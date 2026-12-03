 /***********************************************************************************************//**
 *  SwappingCoordinator implementation.
 *
 *  @class      SwappingCoordinator
 *  @author     Anna C. Gravenhorst (ACG),  anna.caterina.gravenhorst@estudiantat.upc.edu
 *  @date       2026-jun-05
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#include "SwappingCoordinator.hpp"
#include "Lifecycle.hpp"
#include "BellStateMeasurement.hpp"
#include "Oracle.hpp"

#include <ns3/node-list.h>
#include <ns3/ipv4.h>
#include <cmath>
#include <map>

#include <ns3/log.h>
#include <ns3/node.h>

#include <optional>

NS_LOG_COMPONENT_DEFINE("SwappingCoordinator");
NS_OBJECT_ENSURE_REGISTERED(SwappingCoordinator);

namespace {
uint32_t nodeOfIp(const ns3::Ipv4Address& ip)
{
    for (auto it = ns3::NodeList::Begin(); it != ns3::NodeList::End(); ++it)
    {
        ns3::Ptr<ns3::Ipv4> ipv4 = (*it)->GetObject<ns3::Ipv4>();
        if (ipv4 && ipv4->GetInterfaceForAddress(ip) >= 0) return (*it)->GetId();
    }
    return UINT32_MAX;
}
} // namespace

ns3::TypeId SwappingCoordinator::GetTypeId()
{
    static ns3::TypeId tid = ns3::TypeId("SwappingCoordinator")
        .SetParent<ns3::Application>()
        .AddConstructor<SwappingCoordinator>();
    return tid;
}

void SwappingCoordinator::SetBsmEfficiency(double eff)
{
    if (eff < 0.0 || eff > 1.0) throw std::invalid_argument("bsm efficiency must be in [0, 1]");
    m_bsmEff = eff;
    if (eff < 1.0 && !m_bsmRng) m_bsmRng = ns3::CreateObject<ns3::UniformRandomVariable>();
}

ns3::Ptr<HeraldingProcessor> SwappingCoordinator::GetHeraldingProcessor() const
{
    for (uint32_t i = 0; i < GetNode()->GetNApplications(); ++i)
    {
        auto h = ns3::DynamicCast<HeraldingProcessor>(GetNode()->GetApplication(i));
        if (h) return h;
    }
    return nullptr;
}

bool SwappingCoordinator::FindCandidatePair(ns3::Ptr<QuantumLinkTracker> qlt,
                                            Candidate& first, Candidate& second) const
{
    const auto& links = qlt->getLinks();   // oldest-first
    if (links.size() < 2) return false;

    auto it = links.begin();

    // First candidate = oldest entry overall.
    first.local_id  = it->m_local_particle_id;
    first.remote_id = it->m_remote_particle_id;
    first.remote_ip = it->m_remote_ip;
    first.bell_type = it->m_bellType;

    // Second candidate = oldest entry pointing to a different remote node.
    for (++it; it != links.end(); ++it)
    {
        if (it->m_remote_ip != first.remote_ip)
        {
            second.local_id  = it->m_local_particle_id;
            second.remote_id = it->m_remote_particle_id;
            second.remote_ip = it->m_remote_ip;
            second.bell_type = it->m_bellType;
            return true;
        }
    }

    return false; // every link points to the same remote node
}

bool SwappingCoordinator::FindReplacement(ns3::Ptr<QuantumLinkTracker> qlt,
                                          const ns3::Ipv4Address& excluded_ip,
                                          Candidate& out) const
{
    // Failed candidates were auto-erased from the QLT, so they never reappear here.
    for (const auto& log : qlt->getLinks())
    {
        if (log.m_remote_ip == excluded_ip) continue;

        out.local_id  = log.m_local_particle_id;
        out.remote_id = log.m_remote_particle_id;
        out.remote_ip = log.m_remote_ip;
        out.bell_type = log.m_bellType;
        return true;
    }
    return false;
}


bool SwappingCoordinator::TryRetrieve(ns3::Ptr<QuantumMemory> qmem,
                                      Candidate& cand) const
{
    auto qubit = qmem->retrieve_state(cand.local_id);

    if (!qubit)
        return false; 

    cand.qubit = qubit;
    return true;
}

void SwappingCoordinator::DiscardHalf(ns3::Ptr<QuantumLinkTracker> qlt,
                                      ns3::Ptr<HeraldingProcessor> herald,
                                      const Candidate& cand) const
{
    // A successful retrieve leaves the QLT entry in place, so must be erased explicitly.
    qlt->removeEntry(cand.local_id);
    herald->SendDiscardHerald(cand.remote_ip, cand.local_id);
}

void SwappingCoordinator::AttemptSwap()
{
    // Resolve the sibling objects on this node.
    ns3::Ptr<QuantumLinkTracker> qlt  = GetNode()->GetObject<QuantumLinkTracker>();
    ns3::Ptr<QuantumMemory>      qmem = GetNode()->GetObject<QuantumMemory>();
    ns3::Ptr<HeraldingProcessor> herald = GetHeraldingProcessor();

    if (!qlt || !qmem || !herald)
    {
        NS_LOG_WARN("AttemptSwap: missing a required sibling object on this node");
        return;
    }

    /* E4: request targets (SC6) or oracle swap rules */
    if (Oracle::Requests().enabled ||
        (Oracle::Enabled() && (Oracle::Get().ageDiscard || Oracle::Get().delta[Oracle::SWAP] > 0.0)))
    {
        AttemptSwapPolicy(qlt, qmem, herald);
        return;
    }

    // STEP 1 + 2: pick the candidate pair and capture their data 
    Candidate b, c;
    if (!FindCandidatePair(qlt, b, c))
    {
        NS_LOG_INFO("AttemptSwap: no valid candidate pair, nothing to do");
        return;
    }

    // STEP 3: retrieve both halves, replacing on failure 

    // Retrieve b; on failure look for a different-node replacement.
    // Nothing has been retrieved yet on either side, so a dead end just aborts.
    while (!TryRetrieve(qmem, b))
    {
        if (!FindReplacement(qlt, c.remote_ip, b))
        {
            NS_LOG_INFO("AttemptSwap: no replacement for first half, aborting");
            return;
        }
    }

    // Retrieve c; on failure look for a different-node replacement.
    // b is already in hand, so a dead end here means discarding b.
    while (!TryRetrieve(qmem, c))
    {
        if (!FindReplacement(qlt, b.remote_ip, c))
        {
            DiscardHalf(qlt, herald, b);
            NS_LOG_INFO("AttemptSwap: no replacement for second half, discarded first");
            return;
        }
    }

    ExecuteSwap(qlt, herald, b, c);
}

void SwappingCoordinator::ExecuteSwap(ns3::Ptr<QuantumLinkTracker> qlt,
                                      ns3::Ptr<HeraldingProcessor> herald,
                                      Candidate& b, Candidate& c)
{
    // STEP 3.5: Guard — check that both distant partners are still alive.
    // A partner qubit may have been destroyed by its node's fidelity timer while
    // the DISCARD herald is still propagating to us.  Detect this by trying to
    // lock every weak_ptr in each local qubit's QuantumState (excluding itself).
    const auto partnersAlive = [](const std::shared_ptr<Qubit>& q,
                                   uint64_t                       skip_id) -> bool
    {
        for (const auto& [id, weak] : q->GetQuantumState()->GetParticleList())
            if (id != skip_id && !weak.lock()) return false;
        return true;
    };

    const bool b_ok = partnersAlive(b.qubit, static_cast<uint64_t>(b.local_id));
    const bool c_ok = partnersAlive(c.qubit, static_cast<uint64_t>(c.local_id));

    if (!b_ok || !c_ok)
    {
        /* For the half whose partner is dead: the remote node already cleaned up
         * and its discard herald is in-flight — just erase our local QLT entry.
         * For the half whose partner is alive: send it a discard herald so it
         * can clean up its side. */
        if (!b_ok) qlt->removeEntry(b.local_id);
        else       DiscardHalf(qlt, herald, b);

        if (!c_ok) qlt->removeEntry(c.local_id);
        else       DiscardHalf(qlt, herald, c);

        NS_LOG_WARN("AttemptSwap: distant partner destroyed before BSM, aborting swap");
        return;
    }

    // Phase 1 (1.3): the BSM itself fails with probability 1 - bsm_eff -> double discard
    if (m_bsmRng && m_bsmRng->GetValue(0.0, 1.0) > m_bsmEff)
    {
        if (Lifecycle::Enabled())
            Lifecycle::Event(GetNode()->GetId(), "bsm_fail")
                .u64("b", b.local_id).u64("c", c.local_id)
                .u64("rb", b.remote_id).u64("rc", c.remote_id);
        DiscardHalf(qlt, herald, b);
        DiscardHalf(qlt, herald, c);
        NS_LOG_INFO("AttemptSwap: BSM failed (efficiency draw), both halves discarded");
        return;
    }

    // STEP 4: Bell State Measurement
    // b.qubit and c.qubit are collapsed after this call
    BSMResult result = BellStateMeasurement::Perform(b.qubit, c.qubit);

    if (Lifecycle::Enabled())
        Lifecycle::Event(GetNode()->GetId(), "swap")
            .u64("b", b.local_id).u64("c", c.local_id)
            .u64("rb", b.remote_id).u64("rc", c.remote_id)
            .dbl("f", result.fidelity)
            .boolean("ok", result.fidelity >= m_bsmFidelityThresh);

    // STEP 5: fidelity check
    if (result.fidelity < m_bsmFidelityThresh)
    {
        //STEP 6a: low fidelity — discard both halves
        DiscardHalf(qlt, herald, b);
        DiscardHalf(qlt, herald, c);
        NS_LOG_INFO("AttemptSwap: BSM fidelity below threshold, swap discarded");
        return;
    }

    // STEP 6b: success 

    // Resulting Bell type of the new A-D pair. The BSM derives it from the two
    // original Bell types (b.bell_type, c.bell_type) and the measurement bits;
    // it is read here from the surviving qubit's shared state.
    std::optional<QuantumState::BellPairType> bell_opt;
    if (!result.from_control_state.empty())
        bell_opt = result.from_control_state[0]->GetBellType();

    if (!bell_opt.has_value())
    {
        // Resulting state is not a clean Bell pair - treaed as a failed swap - we need bell states to teleport 
        DiscardHalf(qlt, herald, b);
        DiscardHalf(qlt, herald, c);
        NS_LOG_WARN("AttemptSwap: BSM result is not a Bell pair, swap discarded");
        return;
    }
    QuantumState::BellPairType bell_out = bell_opt.value();

    /* E2: the surviving halves now belong to a lower-fidelity pair; re-arm their memories'
     * discard timers so the cut-off follows the true (post-swap) fidelity trajectory. */
    if (!QNoise::Legacy())
    {
        for (const auto* group : {&result.from_control_state, &result.from_target_state})
            for (const auto& q : *group)
            {
                auto n = q ? q->GetNode() : nullptr;
                auto m = n ? n->GetObject<QuantumMemory>() : nullptr;
                if (m && m->contains(q->GetParticleId())) m->RefreshParticle(q->GetParticleId());
            }
    }

    // Clean this repeater's QLT (a successful retrieve left the entries in place).
    qlt->removeEntry(b.local_id);
    qlt->removeEntry(c.local_id);

    recordSwap(result.fidelity, b.remote_ip, c.remote_ip);
    if (Oracle::Requests().enabled)
        Oracle::NoteSwapped(GetNode()->GetId(), nodeOfIp(b.remote_ip), b.remote_id, nodeOfIp(c.remote_ip), c.remote_id);

    // Herald both distant nodes so they re-point their entanglement to each other.
    // To A: its remote particle was b; new partner is D's particle at D's IP.
    herald->SendSwapHerald(b.remote_ip, b.local_id,
                           c.remote_ip, c.remote_id,
                           bell_out);

    // To D: its remote particle was c; new partner is A's particle at A's IP.
    herald->SendSwapHerald(c.remote_ip, c.local_id,
                           b.remote_ip, b.remote_id,
                           bell_out);

    NS_LOG_INFO("AttemptSwap: swap successful, heralds sent to both distant nodes");
}


void SwappingCoordinator::AttemptSwapPolicy(ns3::Ptr<QuantumLinkTracker> qlt,
                                            ns3::Ptr<QuantumMemory> qmem,
                                            ns3::Ptr<HeraldingProcessor> herald)
{
    (void)herald;   /* the deferred execution re-resolves it */
    const uint32_t self = GetNode()->GetId();
    const bool aware = Oracle::Enabled() && Oracle::Get().ageDiscard;

    /* station pairs to serve, most urgent first; empty = any two distinct remotes */
    std::vector<std::pair<uint32_t, uint32_t>> targets;
    if (Oracle::Requests().enabled)
    {
        targets = Oracle::PendingPairsByAge(self);
        if (targets.empty()) return;   /* nothing requested: keep the pairs */
    }

    struct L { Candidate c; uint32_t node; };
    std::vector<L> links;
    for (const auto& log : qlt->getLinks())   /* oldest first */
    {
        Candidate x;
        x.local_id = log.m_local_particle_id; x.remote_id = log.m_remote_particle_id;
        x.remote_ip = log.m_remote_ip;        x.bell_type = log.m_bellType;
        links.push_back({x, nodeOfIp(log.m_remote_ip)});
    }

    const double dS = Oracle::Get().delta[Oracle::SWAP];
    const double Ts = Oracle::CoherenceOf(self);
    /* per-half Werner parameter now (NaN when committed to a deferred swap) */
    std::vector<double> wl(links.size());
    for (size_t i = 0; i < links.size(); ++i)
        wl[i] = m_committed.count(links[i].c.local_id) ? std::nan("")
              : (aware ? Oracle::W(qmem->peek_particle_fidelity(links[i].c.local_id)) : 0.0);
    /* projection factors and threshold per station pair (constant over its halves) */
    struct PairTerms { double e1, e2, wThr; };
    std::map<std::pair<uint32_t, uint32_t>, PairTerms> terms;
    auto termsOf = [&](uint32_t nx, uint32_t ny) -> const PairTerms& {
        auto k = std::make_pair(nx, ny);
        auto it = terms.find(k);
        if (it != terms.end()) return it->second;
        /* delivered fidelity when both ends know the result must reach F*; the decider knows its
         * own actuation delay (O_delta) and projects both pairs to the execution time */
        const double Tx = Oracle::CoherenceOf(nx), Ty = Oracle::CoherenceOf(ny);
        const double h = std::max(Oracle::InfoLatency(self, nx), Oracle::InfoLatency(self, ny));
        double fs = Oracle::Get().fStar;
        if (Oracle::Requests().enabled) fs = Oracle::MinPendingFStar(self, nx, ny);
        return terms.emplace(k, PairTerms{std::exp(-dS * (2.0 / Ts + 1.0 / Tx + 1.0 / Ty)),
                                          std::exp(-h * (1.0 / Tx + 1.0 / Ty)), Oracle::W(fs)}).first->second;
    };
    auto meets = [&](size_t i, size_t j) {
        if (std::isnan(wl[i]) || std::isnan(wl[j])) return false;
        if (!aware) return true;
        const PairTerms& t = termsOf(links[i].node, links[j].node);
        return wl[i] * wl[j] * t.e1 * t.e2 >= t.wThr;
    };

    bool found = false;
    Candidate b, c;
    /* any two distinct remotes, B1 order: oldest first, then oldest to another remote */
    auto searchAny = [&]() {
        for (size_t i = 0; i < links.size() && !found; ++i)
            for (size_t j = i + 1; j < links.size() && !found; ++j)
                if (links[i].node != links[j].node && meets(i, j))
                { b = links[i].c; c = links[j].c; found = true; }
    };
    /* halves to ta (oldest first) x halves to tb: first ta-half that can meet F* with the best
     * tb-half, then the oldest tb-half that does (O(n): the projected W is a product) */
    auto searchPair = [&](uint32_t ta, uint32_t tb) {
        std::vector<size_t> A, B;
        for (size_t i = 0; i < links.size(); ++i) {
            if (std::isnan(wl[i])) continue;
            if (links[i].node == ta) A.push_back(i);
            else if (links[i].node == tb) B.push_back(i);
        }
        if (A.empty() || B.empty()) return;
        if (!aware) { b = links[A[0]].c; c = links[B[0]].c; found = true; return; }
        size_t best = B[0];
        for (size_t j : B) if (wl[j] > wl[best]) best = j;
        for (size_t i : A) {
            if (wl[i] <= 0.0 || !meets(i, best)) continue;
            for (size_t j : B)
                if (meets(i, j)) { b = links[i].c; c = links[j].c; found = true; return; }
        }
    };
    if (targets.empty()) searchAny();
    for (const auto& [ta, tb] : targets) { if (found) break; searchPair(ta, tb); }
    if (!found)
    {
        if (aware) Oracle::LogDecision(self, Oracle::SWAP, "swap_wait", 0.0);
        return;
    }
    Oracle::LogDecision(self, Oracle::SWAP, "swap", 0.0, b.local_id);

    const bool deferred = dS > 0.0;
    if (deferred) { m_committed.insert(b.local_id); m_committed.insert(c.local_id); }
    Oracle::Defer(Oracle::SWAP, [this, b, c, deferred]() mutable {
        if (deferred) { m_committed.erase(b.local_id); m_committed.erase(c.local_id); }
        ns3::Ptr<QuantumLinkTracker> q2 = GetNode()->GetObject<QuantumLinkTracker>();
        ns3::Ptr<QuantumMemory>      m2 = GetNode()->GetObject<QuantumMemory>();
        ns3::Ptr<HeraldingProcessor> h2 = GetHeraldingProcessor();
        /* void if a target vanished during the decision delay */
        if (!q2->hasEntry(b.local_id) || !q2->hasEntry(c.local_id) ||
            !m2->contains(b.local_id) || !m2->contains(c.local_id)) return;
        if (!TryRetrieve(m2, b)) return;
        if (!TryRetrieve(m2, c)) { DiscardHalf(q2, h2, b); return; }
        ExecuteSwap(q2, h2, b, c);
    });
}

void SwappingCoordinator::recordSwap(double fidelity,
                                     const ns3::Ipv4Address& nodeA_ip,
                                     const ns3::Ipv4Address& nodeD_ip)
{
    auto node = GetNode();
    if (!node) return;

    std::ostringstream oss_a, oss_d;
    nodeA_ip.Print(oss_a);
    nodeD_ip.Print(oss_d);

    rapidjson::StringBuffer str_buf;
    rapidjson::Writer<rapidjson::StringBuffer> writer(str_buf);
    writer.StartObject();
    writer.Key("event");
    writer.String("entanglement swap performed");
    writer.Key("repeater_node_id");
    writer.Uint(node->GetId());
    writer.Key("node_a_ip");
    writer.String(oss_a.str().c_str());
    writer.Key("node_c_ip");
    writer.String(oss_d.str().c_str());
    writer.Key("fidelity");
    writer.Double(fidelity);
    writer.EndObject();

    std::string agent = std::to_string(node->GetId()) + ".swapping_coordinator";
    Database::get().storeKeyValue(
        agent,
        std::string("entanglement_swap"),
        std::string(str_buf.GetString())
    );
}