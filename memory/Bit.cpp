/***********************************************************************************************//**
 *  Bit implementation.
 *  @class      Bit
 *  @author     QNSat - Umberto Paganelli (UP), umberto.paganelli@estudiantat.upc.edu
 *  @date       2026-may-29
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#include "Bit.hpp"

Bit::Bit(std::uint64_t id, bool value): m_id(id), m_value(value){}

std::uint64_t Bit::GetBitId() const {
    return m_id;
}

bool Bit::GetValue() const{
    return m_value;
}

void Bit::SetValue(bool value){
    m_value = value;
}