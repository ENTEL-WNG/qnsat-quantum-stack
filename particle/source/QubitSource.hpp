  /***********************************************************************************************//**
 *  QubitSource — Returns a random Qubit (random state) on demand.
 *
 *  @class      QubitSource
 *  @author     QNSat - Paula Martínez Martínez (PMM), paula.martinez.martinez@estudiantat.upc.edu
 *  @date       2026-jun-02
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#ifndef __QUBITSOURCE_HPP__
#define __QUBITSOURCE_HPP__
#include "Qubit.hpp"

class QubitSource : public ns3::Object {
public:
    static ns3::TypeId GetTypeId(void);

    QubitSource(uint32_t sourceNodeID = 0);
    
    std::shared_ptr<Qubit> RandomQubit();
private:
    std::complex<double> alpha;
    std::complex<double> beta;
    uint32_t m_nodeId;
};
#endif