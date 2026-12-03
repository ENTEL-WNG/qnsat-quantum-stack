/***********************************************************************************************//**
 *  ClassicalMemory — This class represents a Classical Memory module.
 *  It extends the generic Memory, adapted to Bit object storage.
 *
 *  @class      ClassicalMemory
 *  @author     QNSat - Umberto Paganelli (UP), umberto.paganelli@estudiantat.upc.edu
 *  @date       2026-may-29
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#ifndef __CLASSICALMEMORY_HPP__
#define __CLASSICALMEMORY_HPP__

#include "dss.hpp"
#include "Memory.hpp"
#include "BitSlot.hpp"
#include "ns3/type-id.h"

#include "ns3/callback.h"

#include <vector>
#include <memory>
#include <cstdint>

enum class ClassicalRemovalCause {
    USER_REQUEST,
    RESET
};

class ClassicalMemory : public Memory {

public:
static ns3::TypeId GetTypeId();
    using RemovalCallback = ns3::Callback<void, std::uint64_t, ClassicalRemovalCause>;
    explicit ClassicalMemory(int totalSlots);
    bool store_bit(std::shared_ptr<Bit> bit);
    std::shared_ptr<Bit> retrieve_bit(std::uint64_t bit_id);
    void SetRemovalCallback(RemovalCallback cb);
    std::vector<std::uint64_t> get_bit_ids() const;
    void reset() override;

private:
    std::vector<BitSlot> slots;
    RemovalCallback m_removalCallback;
    std::shared_ptr<Bit> remove_bit(std::uint64_t bit_id, ClassicalRemovalCause cause);
    void emit_removal_event(const std::shared_ptr<Bit>& bit, ClassicalRemovalCause cause);
    static int ValidateTotalSlots(int totalSlots);
};

#endif /* __CLASSICALMEMORY_HPP__ */