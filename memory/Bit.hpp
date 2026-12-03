/***********************************************************************************************//**
 *  Bit — This class represents a classical bit of information (0 or 1)
 *  It is used as the basic data unit stored inside the classical memory system
 *
 *  @class      Bit
 *  @author     QNSat - Umberto Paganelli (UP), umberto.paganelli@estudiantat.upc.edu
 *  @date       2026-may-29
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#ifndef __BIT_HPP__
#define __BIT_HPP__
#include "dss.hpp"
#include <cstdint>
class Bit {
public:
    Bit(std::uint64_t id, bool value);
    
    std::uint64_t GetBitId() const;
    bool GetValue() const;
    void SetValue(bool value);

private:
    std::uint64_t m_id;
    bool m_value;
};

#endif /* __BIT_HPP__ */