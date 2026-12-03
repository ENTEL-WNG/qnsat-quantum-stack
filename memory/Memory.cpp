/***********************************************************************************************//**
 *  Generic Memory implementation.
 *  @class      Memory
 *  @author     QNSat - Umberto Paganelli (UP), umberto.paganelli@estudiantat.upc.edu
 *  @date       2026-may-28
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#include "Memory.hpp"

// constructor
Memory::Memory(int totalSlots)
    : total_slots(totalSlots),
      available_slots(totalSlots) {}

ns3::TypeId Memory::GetTypeId(){
    static ns3::TypeId tid = ns3::TypeId("Memory")
        .SetParent<ns3::Object>()
        .SetGroupName("DSS");
    return tid;
}

// getters
ns3::Ptr<ns3::Node> Memory::getNode() const {
    return GetObject<ns3::Node>();
}

int Memory::get_total_slots() const {
    return total_slots;
}

int Memory::get_available_slots() const {
    return available_slots;
}

bool Memory::has_available_slots() const {
    return available_slots > 0;
}