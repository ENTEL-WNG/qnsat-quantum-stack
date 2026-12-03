/***********************************************************************************************//**
 *  HeraldHeader implementation.
 *  @class      HeraldHeader
 *  @author     QNSat - Pol Gálvez Casasus (PGC), pol.galvez.casasus@estudiantat.upc.edu
 *  @date       2026-jun-04
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#include "HeraldHeader.hpp"
#include <ns3/log.h>

NS_LOG_COMPONENT_DEFINE("HeraldHeader");

HeraldHeader::HeraldHeader()
    : m_sourceNodeId(0)
    , m_sourceParticleId(0)
    , m_newPartnerIP(ns3::Ipv4Address())
    , m_newParticleId(0)
    , m_bell_pair_type(QuantumState::BellPairType::PHI_PLUS)
{}

ns3::TypeId HeraldHeader::GetTypeId()
{
    static ns3::TypeId tid = ns3::TypeId("HeraldHeader")
        .SetParent<ns3::Header>()
        .AddConstructor<HeraldHeader>();
    return tid;
}

ns3::TypeId HeraldHeader::GetInstanceTypeId() const
{
    return GetTypeId();
}

/* Wire layout (26 bytes):
 *   1 byte  - m_type
 *   4 bytes - m_sourceNodeId
 *   8 bytes - m_sourceParticleId
 *   4 bytes - m_newPartnerIP
 *   8 bytes - m_newParticleId
 *   1 byte  - m_bell_pair_type (QuantumState::BellPairType cast to uint8_t)
 **/
uint32_t HeraldHeader::GetSerializedSize() const
{
    return 1 + 4 + 8 + 4 + 8 + 1; /* 26 bytes */
}

void HeraldHeader::Serialize(ns3::Buffer::Iterator start) const
{
    start.WriteU8(static_cast<uint8_t>(m_type));
    start.WriteHtonU32(m_sourceNodeId);
    start.WriteHtonU64(m_sourceParticleId);
    // Ipv4Address serializes as a 32-bit big-endian integer
    start.WriteHtonU32(m_newPartnerIP.Get());
    start.WriteHtonU64(m_newParticleId);
    start.WriteU8(static_cast<uint8_t>(m_bell_pair_type));
}

uint32_t HeraldHeader::Deserialize(ns3::Buffer::Iterator start)
{
    m_type             = static_cast<HeraldType>(start.ReadU8());
    m_sourceNodeId     = start.ReadNtohU32();
    m_sourceParticleId = start.ReadNtohU64();
    m_newPartnerIP     = ns3::Ipv4Address(start.ReadNtohU32());
    m_newParticleId    = start.ReadNtohU64();
    m_bell_pair_type   = static_cast<QuantumState::BellPairType>(start.ReadU8());
    return GetSerializedSize();
}

void HeraldHeader::Print(std::ostream& os) const
{
    const char* typeStr[] = { "QUBIT_RETRIEVED", "QUBIT_DISCARDED", "QUBIT_SWAPPED" };
    os << "HeraldHeader ["
       << " type=" << typeStr[static_cast<uint8_t>(m_type)]
       << " srcNodeId=" << m_sourceNodeId
       << " srcParticleId=" << m_sourceParticleId
       << " newPartnerIP=" << m_newPartnerIP // Can be ignored if type isn't QUBIT_SWAPPED
       << " newParticleId=" << m_newParticleId // Can be ignored if type isn't QUBIT_SWAPPED
       << " bellPairType=" << static_cast<uint8_t>(m_bell_pair_type) // Can be ignored if type isn't QUBIT_SWAPPED
       << " ]";

    // i.e. Hey! I've swapped a particle (according to type)
    // I'm srcNodeId, and I've swapped srcParticleId
    // Your new partner particle is in a node with IP = newParticleIP and has ID = newParticleId
    // The resulting Bell Pair Type is bell_pair_type
}

// --- Getters ---
HeraldType              HeraldHeader::GetType()             const { return m_type; }
uint32_t                HeraldHeader::GetSourceNodeId()     const { return m_sourceNodeId; }
uint64_t                HeraldHeader::GetSourceParticleId() const { return m_sourceParticleId; }
ns3::Ipv4Address        HeraldHeader::GetNewPartnerIP()     const { return m_newPartnerIP; }
uint64_t                HeraldHeader::GetNewParticleId()    const { return m_newParticleId; }
QuantumState::BellPairType  HeraldHeader::GetBellPairType()  const { return m_bell_pair_type; }

// --- Setters ---
void HeraldHeader::SetType(HeraldType type)                       { m_type = type; }
void HeraldHeader::SetSourceNodeId(uint32_t id)                   { m_sourceNodeId = id; }
void HeraldHeader::SetSourceParticleId(uint64_t id)               { m_sourceParticleId = id; }
void HeraldHeader::SetNewPartnerIP(ns3::Ipv4Address ip)           { m_newPartnerIP = ip; }
void HeraldHeader::SetNewParticleId(uint64_t id)                  { m_newParticleId = id; }
void HeraldHeader::SetBellPairType(QuantumState::BellPairType type){ m_bell_pair_type = type; }