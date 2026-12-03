  /***********************************************************************************************//**
 *  QubitSource implementation.
 *
 *  @class      QubitSource
 *  @author     QNSat - Paula Martínez Martínez (PMM), paula.martinez.martinez@estudiantat.upc.edu
 *  @date       2026-jun-02
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#include "QubitSource.hpp"
#include <cstdlib>

ns3::TypeId QubitSource::GetTypeId(void) {
    static ns3::TypeId tid = ns3::TypeId("QubitSource")
        .SetParent<ns3::Object>()
        .SetGroupName("Quantum");
    return tid;
}

QubitSource::QubitSource(uint32_t sourceNodeID)
    : m_nodeId(sourceNodeID)
{
}

std::shared_ptr<Qubit> QubitSource::RandomQubit() {
    double randomAlpha_real = ((double)std::rand() / RAND_MAX) * 2.0 - 1.0;
    double randomAlpha_imag = ((double)std::rand() / RAND_MAX) * 2.0 - 1.0;
    double randomBeta_real  = ((double)std::rand() / RAND_MAX) * 2.0 - 1.0;
    double randomBeta_imag  = ((double)std::rand() / RAND_MAX) * 2.0 - 1.0;

    alpha = std::complex<double>(randomAlpha_real, randomAlpha_imag);
    beta  = std::complex<double>(randomBeta_real,  randomBeta_imag);

    double fidelity = 1.0;
    return Qubit::Create(UINT64_MAX, m_nodeId, alpha, beta, fidelity);
}