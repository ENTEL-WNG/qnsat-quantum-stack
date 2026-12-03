/***********************************************************************************************//**
 *  QuantumLinkTracker — NS-3 Object that logs all the quantum links (stored particle with remote entanglement) for the attached node.
 *  Protocol based (updated on actions or heralds) entanglement logger, one per node.
 *
 *  @class      QuantumLinkTracker
 *  @author     QNSat - Pol Gálvez Casasus (PGC), pol.galvez.casasus@estudiantat.upc.edu
 *  @date       2026-jun-01
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#ifndef __QUANTUM_LINK_TRACKER_HPP__
#define __QUANTUM_LINK_TRACKER_HPP__

#include "QuantumState.hpp"
#include "Database.hpp"

#include <ns3/object.h>
#include <ns3/ipv4-address.h>
#include <ns3/log.h>
#include "ns3/simulator.h"
#include "ns3/log.h"
#include "ns3/node.h"

#include <list>
#include <optional>
#include <unordered_map>
#include <cstdint>
#include <rapidjson/writer.h>
#include <rapidjson/stringbuffer.h>


class QuantumLinkTracker : public ns3::Object
{
public:

    //  Data log for one established quantum link as seen by this node 
    struct QuantumLinkLog
    {
        uint64_t                  m_local_particle_id;
        uint64_t                  m_remote_particle_id;
        ns3::Ipv4Address          m_remote_ip;
        QuantumState::BellPairType m_bellType; // always defined (not optional), since quantum links are maximally entangled
    };

    static ns3::TypeId GetTypeId();

    // Creates a new QuantumLinkLog entry in m_links
    // Logs an NS_LOG_WARN and overwrites if an entry already exists for local_particle_id (the old entry is removed first)
    void createEntry(uint64_t local_particle_id, uint64_t remote_particle_id, ns3::Ipv4Address remote_ip, QuantumState::BellPairType bellType);

    // Removes the QuantumLinkLog entry keyed on local_particle_id. Returns the removed entry.
    // Logs an NS_LOG_WARN and throws std::out_of_range if no entry exists.
    QuantumLinkLog removeEntry(uint64_t local_particle_id);

    // Returns the local_particle_id of the entry whose m_remote_particle_id matches the argument.
    // Performs a linear scan (O(n)); acceptable because quantum memory per node is small.
    // Throws std::out_of_range if no matching entry exists.
    uint64_t findLocalByRemoteParticle(uint64_t remote_particle_id) const;

    // Updates the entry for local_particle_id with new remote information
    // Used when a swapping herald arrives and the remote entanglement partner has changed.  Implemented as removeEntry + createEntry.
    void updateEntry(uint64_t local_particle_id, uint64_t remote_particle_id, ns3::Ipv4Address remote_ip, QuantumState::BellPairType bellType);

    // Returns a const reference to the entry for local_particle_id
    // Throws std::out_of_range if no entry exists
    const QuantumLinkLog& getEntry(uint64_t local_particle_id) const;

    // Returns true if an entry for local_particle_id exists.
    bool hasEntry(uint64_t local_particle_id) const;

    // Returns true if no entries are logged on this node.
    bool isEmpty() const { return m_links.empty(); }

    // Returns the QuantumLinkLog of the most recently created entry whose
    // m_remote_ip matches remote_ip, or std::nullopt if no such entry exists.
    // Performs a reverse linear scan (O(n)); acceptable for small link tables.
    std::optional<QuantumLinkLog> findNewestByRemoteIp(ns3::Ipv4Address remote_ip) const;

    // Getter to List of all QuantumLinkLogs
	const std::list<QuantumLinkLog>& getLinks() const { return m_links; }

private:

    // List of all QuantumLinkLogs
    std::list<QuantumLinkLog> m_links;

    // O(1) lookup from local particle ID to the corresponding list node.
    std::unordered_map<uint64_t, std::list<QuantumLinkLog>::iterator> m_idIndices;

    std::string getRemovalValue(uint64_t local_particle_id);
    std::string getEntanglementValue(uint64_t local_particle_id, uint64_t remote_particle_id, ns3::Ipv4Address remote_ip);
    void recordEntanglement(uint64_t local_particle_id, uint64_t remote_particle_id, ns3::Ipv4Address remote_ip);
    void recordRemoveEntanglement(uint64_t local_particle_id);
};

#endif /* __QUANTUM_LINK_TRACKER_HPP__ */