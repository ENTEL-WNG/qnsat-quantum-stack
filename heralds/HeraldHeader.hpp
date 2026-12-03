/***********************************************************************************************//**
 *  HeraldHeader — NS-3 Header specific for quantum networking heralds
 *  Specifies herarld type (retrieved/success, discarded or swapped) and relevant info
 *
 *  @class      HeraldHeader
 *  @author     QNSat - Pol Gálvez Casasus (PGC), pol.galvez.casasus@estudiantat.upc.edu
 *  @date       2026-jun-04
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/
#ifndef __HERALD_HEADER_HPP__
#define __HERALD_HEADER_HPP__

#include <ns3/header.h>
#include <ns3/ipv4-address.h>
#include "QuantumState.hpp"

enum class HeraldType : uint8_t
{
    QUBIT_RETRIEVED = 0,
    QUBIT_DISCARDED = 1,
    QUBIT_SWAPPED   = 2
};

class HeraldHeader : public ns3::Header
{
public:
    HeraldHeader();

    static ns3::TypeId GetTypeId();
    ns3::TypeId GetInstanceTypeId() const override;

    uint32_t GetSerializedSize() const override;
    void Serialize(ns3::Buffer::Iterator start) const override;
    uint32_t Deserialize(ns3::Buffer::Iterator start) override;
    void Print(std::ostream& os) const override;

    // Getters
    HeraldType              GetType()             const;
    uint32_t                GetSourceNodeId()     const;
    uint64_t                GetSourceParticleId() const;
    ns3::Ipv4Address        GetNewPartnerIP()     const;
    uint64_t                GetNewParticleId()    const;
    QuantumState::BellPairType  GetBellPairType()     const;

    // Setters
    void SetType(HeraldType type);
    void SetSourceNodeId(uint32_t id);
    void SetSourceParticleId(uint64_t id);
    void SetNewPartnerIP(ns3::Ipv4Address ip);
    void SetNewParticleId(uint64_t id);
    void SetBellPairType(QuantumState::BellPairType type);

private:
    HeraldType           m_type;
    uint32_t             m_sourceNodeId;     /* Informative about who sent the herald. */
    uint64_t             m_sourceParticleId; /* Particle ID that has suffered a change. So destination's QLT knows which log to tackle. */
    ns3::Ipv4Address     m_newPartnerIP;     /* If a swapping is done, to change partner node. */
    uint64_t             m_newParticleId;    /* If a swapping is done, to change partner particle. */
    QuantumState::BellPairType  m_bell_pair_type;  /* Bell pair type after swapping, computed by the swap node. */
};

#endif /* __HERALD_HEADER_HPP__ */