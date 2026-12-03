  /***********************************************************************************************//**
 *  EntanglementSource implementation.
 *
 *  @class      EntanglementSource
 *  @author     QNSat - Paula Martínez Martínez (PMM), paula.martinez.martinez@estudiantat.upc.edu
 *  @date       2026-jun-02
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#include "EntanglementSource.hpp"
#include "QuantumState.hpp"
#include <ns3/random-variable-stream.h>
#include <cmath>
#include <complex>
#include "Qubit.hpp"
#include "HadamardGate.hpp"
#include "CnotGate.hpp"
#include <ns3/object.h>
#include <ns3/ipv4.h> 
#include <ns3/node-list.h>

ns3::TypeId EntanglementSource::GetTypeId(void) {
    static ns3::TypeId tid = ns3::TypeId("EntanglementSource").SetParent<ns3::Object>().SetGroupName("Quantum");
    return tid;
}
std::pair<std::shared_ptr<Qubit>, std::shared_ptr<Qubit>> EntanglementSource::randomBellPair() {
    ns3::Ptr<ns3::UniformRandomVariable> rng = ns3::CreateObject<ns3::UniformRandomVariable>();
    int option = static_cast<int>(rng->GetInteger(0, 3));
    uint32_t node_id = GetNodeId();
    double fidelity = m_f0;

    auto qubitA = Qubit::Create(UINT64_MAX, node_id, {1.0, 0.0}, {0.0, 0.0}, fidelity);
    auto qubitB = Qubit::Create(UINT64_MAX, node_id, {1.0, 0.0}, {0.0, 0.0}, fidelity);

    uint64_t idA = qubitA->GetParticleId();
    uint64_t idB = qubitB->GetParticleId();

    QuantumState::tuple_list particleList;
    particleList.emplace_back(idA, qubitA->weak_from_this());
    particleList.emplace_back(idB, qubitB->weak_from_this());
    std::shared_ptr<QuantumState> stateAB =std::make_shared<QuantumState>(particleList, fidelity);
    qubitA->SetQuantumState(stateAB);
    qubitB->SetQuantumState(stateAB);

    switch (option) {
        case 0: // PHI_PLUS: |00> 
            stateAB->SetState((QuantumState::ComplexVector(4) << 1.0, 0.0, 0.0, 0.0).finished());
            break;
        case 1: // PHI_MINUS: |10> 
            stateAB->SetState((QuantumState::ComplexVector(4) << 0.0, 0.0, 1.0, 0.0).finished());
            break;
        case 2: // PSI_PLUS: |01>
            stateAB->SetState((QuantumState::ComplexVector(4) << 0.0, 1.0, 0.0, 0.0).finished());
            break;
        default: // PSI_MINUS: |11>
            stateAB->SetState((QuantumState::ComplexVector(4) << 0.0, 0.0, 0.0, 1.0).finished());
            break;
    }
    HadamardGate hGate;
    CnotGate cnotGate;
    hGate.Apply(*stateAB, {1});
    cnotGate.Apply(*stateAB, {1, 0});
    return std::make_pair(qubitA, qubitB);
}
std::pair<std::shared_ptr<Qubit>, std::shared_ptr<Qubit>> EntanglementSource::fastCreateBellPair(QuantumState::BellPairType type) {
    uint32_t node_id = GetNodeId();
    double fidelity = m_f0;
    const double inv_sqrt2 = 1.0 / std::sqrt(2.0);

    auto qubitA = Qubit::Create(UINT64_MAX, node_id, {1.0, 0.0}, {0.0, 0.0}, fidelity);
    auto qubitB = Qubit::Create(UINT64_MAX, node_id, {1.0, 0.0}, {0.0, 0.0}, fidelity);

    QuantumState::tuple_list particleList;
    particleList.emplace_back(qubitA->GetParticleId(), qubitA->weak_from_this());
    particleList.emplace_back(qubitB->GetParticleId(), qubitB->weak_from_this());
    std::shared_ptr<QuantumState> stateAB = std::make_shared<QuantumState>(particleList, fidelity);
    qubitA->SetQuantumState(stateAB);
    qubitB->SetQuantumState(stateAB);

    switch (type) {
        case QuantumState::BellPairType::PHI_PLUS:
            stateAB->SetState((QuantumState::ComplexVector(4) << inv_sqrt2, 0.0, 0.0,  inv_sqrt2).finished());
            break;
        case QuantumState::BellPairType::PHI_MINUS:
            stateAB->SetState((QuantumState::ComplexVector(4) << inv_sqrt2, 0.0, 0.0, -inv_sqrt2).finished());
            break;
        case QuantumState::BellPairType::PSI_PLUS:
            stateAB->SetState((QuantumState::ComplexVector(4) << 0.0, inv_sqrt2,  inv_sqrt2, 0.0).finished());
            break;
        case QuantumState::BellPairType::PSI_MINUS:
            stateAB->SetState((QuantumState::ComplexVector(4) << 0.0, inv_sqrt2, -inv_sqrt2, 0.0).finished());
            break;
    }
    return std::make_pair(qubitA, qubitB);
}

std::pair<std::shared_ptr<Qubit>, std::shared_ptr<Qubit>> EntanglementSource::fastRandomBellPair() {
    ns3::Ptr<ns3::UniformRandomVariable> rng = ns3::CreateObject<ns3::UniformRandomVariable>();
    int option = static_cast<int>(rng->GetInteger(0, 3));
    uint32_t node_id = GetNodeId();
    double fidelity = m_f0;

    const double inv_sqrt2 = 1.0 / std::sqrt(2.0);

    auto qubitA = Qubit::Create(UINT64_MAX, node_id, {1.0, 0.0}, {0.0, 0.0}, fidelity);
    auto qubitB = Qubit::Create(UINT64_MAX, node_id, {1.0, 0.0}, {0.0, 0.0}, fidelity);

    QuantumState::tuple_list particleList;
    particleList.emplace_back(qubitA->GetParticleId(), qubitA->weak_from_this());
    particleList.emplace_back(qubitB->GetParticleId(), qubitB->weak_from_this());
    std::shared_ptr<QuantumState> stateAB = std::make_shared<QuantumState>(particleList, fidelity);
    qubitA->SetQuantumState(stateAB);
    qubitB->SetQuantumState(stateAB);

    switch (option) {
        case 0: /* PHI_PLUS:  (|00> + |11>) / sqrt(2) */
            stateAB->SetState((QuantumState::ComplexVector(4) << inv_sqrt2, 0.0, 0.0,  inv_sqrt2).finished());
            break;
        case 1: /* PHI_MINUS: (|00> - |11>) / sqrt(2) */
            stateAB->SetState((QuantumState::ComplexVector(4) << inv_sqrt2, 0.0, 0.0, -inv_sqrt2).finished());
            break;
        case 2: /* PSI_PLUS:  (|01> + |10>) / sqrt(2) */
            stateAB->SetState((QuantumState::ComplexVector(4) << 0.0, inv_sqrt2,  inv_sqrt2, 0.0).finished());
            break;
        default: /* PSI_MINUS: (|01> - |10>) / sqrt(2) */
            stateAB->SetState((QuantumState::ComplexVector(4) << 0.0, inv_sqrt2, -inv_sqrt2, 0.0).finished());
            break;
    }
    return std::make_pair(qubitA, qubitB);
}

