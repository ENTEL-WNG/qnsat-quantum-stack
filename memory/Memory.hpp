/***********************************************************************************************//**
 *  Memory — NS-3 Object that represents a GENERIC *PUBLIC* memory resource within the system and serves as a
 *  common abstraction for both QuantumMemory and ClassicalMemory modules.
 *  In particular it provides:
 *  the id of the memory, can be both quantum and classical
 *  the total slots of the memory
 *  the total available slots of the memory
 * 
 *  The user can use it to verify if the memory is accessible, verify the id (ex: where is located)
 * 
 *  SHARED ATTRIBUTES:
 *  memory_id : const int
 *  total_slots : const int
 *  available_slots : int
 *
 *  @class      Memory
 *  @author     QNSat - Umberto Paganelli (UP), umberto.paganelli@estudiantat.upc.edu
 *  @date       2026-may-28
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#ifndef __MEMORY_HPP__
#define __MEMORY_HPP__

#include "dss.hpp"
#include "ns3/type-id.h"
#include "ns3/object.h"
#include "ns3/node.h"

class Memory : public ns3::Object {

protected:
    const int total_slots;
    int available_slots;

public:
    explicit Memory(int totalSlots);
    virtual ~Memory() = default;

    static ns3::TypeId GetTypeId();

    ns3::Ptr<ns3::Node> getNode() const;
    int get_total_slots() const;
    int get_available_slots() const;

    bool has_available_slots() const;

    virtual void reset() = 0;
};

#endif /* __MEMORY_HPP__ */