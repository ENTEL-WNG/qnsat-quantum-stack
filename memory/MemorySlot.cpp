/***********************************************************************************************//**
 *  Generic MemorySlot implementation.
 *  @class      MemorySlot
 *  @author     QNSat - Umberto Paganelli (UP), umberto.paganelli@estudiantat.upc.edu
 *  @date       2026-may-28
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#include "MemorySlot.hpp"

void MemorySlot::set_time(const ns3::Time& time){
    storage_time = time;
}

ns3::Time MemorySlot::get_time() const{
    return storage_time;
}