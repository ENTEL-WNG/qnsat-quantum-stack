 /***********************************************************************************************//**
 *  MemorySlot — This class represents a generic memory slot within a memory module.
 *  It serves as a common abstraction for both QuantumSlot and BitSlot.
 *
 *  SHARED ATTRIBUTES:
 *  - storage_time: NS3 time-> simulation time at which the element is stored
 *
 *  This class provides the minimal structure required by all types of
 *  memory slots, while specific data and behavior are implemented in
 *  derived classes.
 *
 *  @class      MemorySlot
 *  @author     QNSat - Umberto Paganelli (UP), umberto.paganelli@estudiantat.upc.edu
 *  @date       2026-may-28
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#ifndef __MEMORYSLOT_HPP__
#define __MEMORYSLOT_HPP__

#include "dss.hpp"
#include <ns3/nstime.h>

class MemorySlot {
protected:
    ns3::Time storage_time;

public:
    // setters
    void set_time(const ns3::Time& time);

    // getters
    ns3::Time get_time() const;
};

#endif /* __MEMORYSLOT_HPP__ */