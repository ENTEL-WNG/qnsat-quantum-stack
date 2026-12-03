/***********************************************************************************************//**
 *  ClassicalMemory implementation.
 *  @class      ClassicalMemory
 *  @author     QNSat - Umberto Paganelli (UP), umberto.paganelli@estudiantat.upc.edu
 *  @date       2026-may-29
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#include "ClassicalMemory.hpp"

#include "ns3/simulator.h"
#include "ns3/log.h"

#include <stdexcept>

NS_LOG_COMPONENT_DEFINE("ClassicalMemory");

int ClassicalMemory::ValidateTotalSlots(int totalSlots)
{
    if (totalSlots <= 0) {
        throw std::invalid_argument("total_slots must be > 0");
    }

    return totalSlots;
}

ns3::TypeId ClassicalMemory::GetTypeId()
{
    static ns3::TypeId tid = ns3::TypeId("ClassicalMemory")
        .SetParent<Memory>()
        .SetGroupName("DSS");
    return tid;
}

ClassicalMemory::ClassicalMemory(int totalSlots)
    : Memory(ValidateTotalSlots(totalSlots)),
    slots(static_cast<size_t>(totalSlots)){}

bool ClassicalMemory::store_bit(std::shared_ptr<Bit> bit)
{
    if (!bit)throw std::invalid_argument("Cannot store null Bit");

    if (!has_available_slots()) return false;

    for (size_t i = 0; i < slots.size(); ++i) {
        if (slots[i].is_empty()) {
            slots[i].set_bit(bit);
            slots[i].set_time(ns3::Simulator::Now());

            available_slots--;

            return true;
        }
    }

    return false;
}

std::shared_ptr<Bit> ClassicalMemory::retrieve_bit(std::uint64_t bit_id){
    return remove_bit(bit_id, ClassicalRemovalCause::USER_REQUEST);
}

void ClassicalMemory::SetRemovalCallback(RemovalCallback cb){
    m_removalCallback = cb;
}

std::vector<std::uint64_t> ClassicalMemory::get_bit_ids() const{
    std::vector<std::uint64_t> ids;

    for (const auto& slot : slots) {
        if (!slot.is_empty()) {
            ids.push_back(slot.get_bit()->GetBitId());
        }
    }

    return ids;
}

void ClassicalMemory::reset(){
    for (size_t i = 0; i < slots.size(); ++i) {
        if (!slots[i].is_empty()) {
            std::shared_ptr<Bit> bit = slots[i].retrieve_bit();
            emit_removal_event(bit, ClassicalRemovalCause::RESET);
        }

        slots[i].reset();
    }

    available_slots = total_slots;
}

std::shared_ptr<Bit> ClassicalMemory::remove_bit(std::uint64_t bit_id, ClassicalRemovalCause cause){
    for (size_t i = 0; i < slots.size(); ++i) {
        if (!slots[i].is_empty() &&
            slots[i].get_bit()->GetBitId() == bit_id) {

            std::shared_ptr<Bit> bit = slots[i].retrieve_bit();

            if (available_slots < total_slots) {
                available_slots++;
            }

            emit_removal_event(bit, cause);

            return bit;
        }
    }

    throw std::runtime_error("Bit not found in classical memory");
}

void ClassicalMemory::emit_removal_event(const std::shared_ptr<Bit>& bit, ClassicalRemovalCause cause){
    ns3::Time now = ns3::Simulator::Now();

    NS_LOG_INFO("" << now.GetSeconds() << "s Bit " << bit->GetBitId()<< " removed from classical memory");

    if (!m_removalCallback.IsNull()) {
        m_removalCallback(bit->GetBitId(), cause);
    }
}