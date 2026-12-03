 /***********************************************************************************************//**
 *  BitSlot — This class represents a bit memory slot within a classical memory module.
 *  It extends the generic MemorySlot to store a single Bit.
 *
 *  @class      BitSlot
 *  @author     QNSat - Umberto Paganelli (UP), umberto.paganelli@estudiantat.upc.edu
 *  @date       2026-may-29
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#ifndef __BITSLOT_HPP__
#define __BITSLOT_HPP__

#include "dss.hpp"
#include "MemorySlot.hpp"
#include "Bit.hpp"

#include <memory>

class BitSlot : public MemorySlot {

public:
    void set_bit(std::shared_ptr<Bit> bit);
    std::shared_ptr<Bit> get_bit() const;
    std::shared_ptr<Bit> retrieve_bit();
    void reset();
    bool is_empty() const;

private:
    std::shared_ptr<Bit> saved_bit;
    void throw_empty_error() const;
};

#endif /* __BITSLOT_HPP__ */