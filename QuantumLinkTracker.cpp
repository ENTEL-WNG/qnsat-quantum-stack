/***********************************************************************************************//**
 *  QuantumLinkTracker implementation.
 *
 *  @class      QuantumLinkTracker
 *  @author     QNSat - Pol Gálvez Casasus (PGC), pol.galvez.casasus@estudiantat.upc.edu
 *  @date       2026-jun-01
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#include "QuantumLinkTracker.hpp"

#include <stdexcept>
#include <sstream>

NS_LOG_COMPONENT_DEFINE("QuantumLinkTracker");


ns3::TypeId QuantumLinkTracker::GetTypeId()
{
    static ns3::TypeId tid = ns3::TypeId("QuantumLinkTracker")
        .SetParent<ns3::Object>();
    return tid;
}

void QuantumLinkTracker::createEntry(uint64_t local_particle_id, uint64_t remote_particle_id, ns3::Ipv4Address remote_ip, QuantumState::BellPairType bellType)
{
    // Warn and evict any record for the same local ID
    if (m_idIndices.count(local_particle_id))
    {
        NS_LOG_WARN("QuantumLinkTracker::createEntry — entry already exists for "
                    "local_particle_id=" << local_particle_id
                    << ". Overwriting stale record.");
        // Erase the list node via its cached iterator, then remove the index
        m_links.erase(m_idIndices.at(local_particle_id));
        m_idIndices.erase(local_particle_id);
    }

    // Insert at the back of the list and cache the iterator.
    m_links.push_back({local_particle_id, remote_particle_id, remote_ip, bellType});
    m_idIndices[local_particle_id] = std::prev(m_links.end());
    recordEntanglement(local_particle_id, remote_particle_id, remote_ip);
    recordEntanglement(local_particle_id, remote_particle_id, remote_ip);
}

QuantumLinkTracker::QuantumLinkLog QuantumLinkTracker::removeEntry(uint64_t local_particle_id)
{
    auto idx_it = m_idIndices.find(local_particle_id);

    if (idx_it == m_idIndices.end())
    {
        NS_LOG_WARN("QuantumLinkTracker::removeEntry — no entry for "
                    "local_particle_id=" << local_particle_id << ".");
        std::ostringstream oss;
        oss << "QuantumLinkTracker::removeEntry: no entry for local_particle_id="
            << local_particle_id;
        throw std::out_of_range(oss.str());
    }

    // Copy the record before erasing so we can return it.
    QuantumLinkLog removed = *(idx_it->second);

    m_links.erase(idx_it->second);   // only this node is invalidated
    m_idIndices.erase(idx_it);
    recordRemoveEntanglement(local_particle_id);
    recordRemoveEntanglement(local_particle_id);

    return removed;
}

void QuantumLinkTracker::updateEntry(uint64_t local_particle_id, uint64_t remote_particle_id, ns3::Ipv4Address remote_ip, QuantumState::BellPairType bellType)
{
    // removeEntry already warns/throws if the ID is unknown.
    removeEntry(local_particle_id);
    createEntry(local_particle_id, remote_particle_id, remote_ip, bellType);
}

const QuantumLinkTracker::QuantumLinkLog& QuantumLinkTracker::getEntry(uint64_t local_particle_id) const
{
    auto idx_it = m_idIndices.find(local_particle_id);

    if (idx_it == m_idIndices.end())
    {
        std::ostringstream oss;
        oss << "QuantumLinkTracker::getEntry: no entry for local_particle_id="
            << local_particle_id;
        throw std::out_of_range(oss.str());
    }

    return *(idx_it->second);
}

bool QuantumLinkTracker::hasEntry(uint64_t local_particle_id) const
{
    return m_idIndices.count(local_particle_id) > 0;
}

uint64_t QuantumLinkTracker::findLocalByRemoteParticle(uint64_t remote_particle_id) const
{
    for(const auto& log : m_links) {
        if(log.m_remote_particle_id == remote_particle_id) {
            return log.m_local_particle_id;
        }
    }

    std::ostringstream oss;
    oss << "QuantumLinkTracker::findLocalByRemoteParticle: no entry for remote_particle_id="
        << remote_particle_id;
    throw std::out_of_range(oss.str());
}

std::optional<QuantumLinkTracker::QuantumLinkLog>
QuantumLinkTracker::findNewestByRemoteIp(ns3::Ipv4Address remote_ip) const
{
    /* Entries are appended to the back of m_links, so reverse iteration gives
     * the most recently created entry first. */
    for (auto it = m_links.rbegin(); it != m_links.rend(); ++it)
    {
        if (it->m_remote_ip == remote_ip)
        {
            return *it;
        }
    }
    return std::nullopt;
}

void QuantumLinkTracker::recordEntanglement(uint64_t local_particle_id,
                                            uint64_t remote_particle_id,
                                            ns3::Ipv4Address remote_ip)
{
    ns3::Ptr<ns3::Node> node = GetObject<ns3::Node>();
    if (!node) return;

    uint32_t nodeId = node->GetId();

    std::string value = getEntanglementValue(local_particle_id, remote_particle_id, remote_ip);
    std::string agent = std::to_string(nodeId) + ".quantum_link_tracker";

    Database::get().storeKeyValue(agent, "new_entanglement", value);
}

void QuantumLinkTracker::recordRemoveEntanglement(uint64_t local_particle_id)
{
    ns3::Ptr<ns3::Node> node = GetObject<ns3::Node>();
    if (!node) return;

    uint32_t nodeId = node->GetId();

    std::string value = getRemovalValue(local_particle_id);
    std::string agent = std::to_string(nodeId) + ".quantum_link_tracker";

    Database::get().storeKeyValue(agent, "entanglement_removed", value);
}

std::string QuantumLinkTracker::getEntanglementValue(uint64_t local_particle_id, uint64_t remote_particle_id, ns3::Ipv4Address remote_ip)
{
    std::ostringstream oss_a;
    remote_ip.Print(oss_a);
    
    rapidjson::StringBuffer str_buf;
    rapidjson::Writer<rapidjson::StringBuffer> writer(str_buf);
    writer.StartObject();
    writer.Key("event");
    writer.String("new entanglement");
    writer.Key("Local particle");
    writer.String(std::to_string(local_particle_id).c_str());
    writer.Key("Remote particle");
    writer.String(std::to_string(remote_particle_id).c_str());
    writer.Key("Remote address");
    writer.String(oss_a.str().c_str());
    writer.EndObject();

    return str_buf.GetString();
}

std::string QuantumLinkTracker::getRemovalValue(uint64_t local_particle_id)
{
    rapidjson::StringBuffer str_buf;
    rapidjson::Writer<rapidjson::StringBuffer> writer(str_buf);
    writer.StartObject();
    writer.Key("event");
    writer.String("entanglement removed");
    writer.Key("Local particle affected");
    writer.String(std::to_string(local_particle_id).c_str());
    writer.EndObject();

    return str_buf.GetString();
}
