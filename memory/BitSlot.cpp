/***********************************************************************************************//**
 *  BitSlot implementation.
 *  @class      BitSlot
 *  @author     QNSat - Umberto Paganelli (UP), umberto.paganelli@estudiantat.upc.edu
 *  @date       2026-may-29
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#include "BitSlot.hpp"

#include <stdexcept>

void BitSlot::set_bit(std::shared_ptr<Bit> bit){
    if (!bit) {
        throw std::invalid_argument("Cannot store null Bit in BitSlot");
    }

    saved_bit = bit;
}

std::shared_ptr<Bit> BitSlot::get_bit() const{
    if (is_empty()) {
        throw_empty_error();
    }

    return saved_bit;
}

std::shared_ptr<Bit> BitSlot::retrieve_bit(){
    if (is_empty()) {
        throw_empty_error();
    }

    std::shared_ptr<Bit> bit = saved_bit;
    reset();

    return bit;
}

void BitSlot::reset(){
    saved_bit.reset();
}

bool BitSlot::is_empty() const{
    return saved_bit == nullptr;
}

void BitSlot::throw_empty_error() const{
    throw std::runtime_error("The bit slot is empty!");
}