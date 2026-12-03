  /***********************************************************************************************//**
 *  EntanglementSource — Returns a random Bell pair on demand.
 *  randomBellPair() uses quantum gates to create the Bell pair state, while fastRandomBellPair() directly sets the state vector (more efficient).
 *  fastCreateBellPair(QuantumState::BellPairType type) creates the Bell Pair of the specified type, without gates.
 *
 *  @class      EntanglementSource
 *  @author     QNSat - Paula Martínez Martínez (PMM), paula.martinez.martinez@estudiantat.upc.edu
 *  @date       2026-jun-02
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#ifndef ENTANGLEMENTSOURCE_HPP
#define ENTANGLEMENTSOURCE_HPP

#include "Qubit.hpp"
#include "QuantumState.hpp"
#include <utility>
#include <memory>
#include <stdexcept>
#include <ns3/object.h>
#include <ns3/node.h>
#include <ns3/random-variable-stream.h>
#include <ns3/node.h>   
#include <ns3/object.h>
#include "HadamardGate.hpp"
#include "CnotGate.hpp"


class EntanglementSource : public ns3::Object {
public:
    static ns3::TypeId GetTypeId(void);

    EntanglementSource() = default;

    uint32_t GetNodeId(void) const {
        ns3::Ptr<ns3::Node> node = GetObject<ns3::Node>();
        if (!node) 
        {
            throw std::runtime_error("EntanglementSource not attached to a node");
        }
        return node->GetId();
    }

    std::pair<std::shared_ptr<Qubit>, std::shared_ptr<Qubit>> randomBellPair();
    std::pair<std::shared_ptr<Qubit>, std::shared_ptr<Qubit>> fastRandomBellPair();
    std::pair<std::shared_ptr<Qubit>, std::shared_ptr<Qubit>> fastCreateBellPair(QuantumState::BellPairType type);

    /* E1 (journal): fidelity F0 of freshly generated pairs (Werner state). Default 1.0. */
    void   SetInitialFidelity(double f0) { m_f0 = f0; }
    double GetInitialFidelity(void) const { return m_f0; }

private:
    double m_f0 = 1.0;
};

#endif
