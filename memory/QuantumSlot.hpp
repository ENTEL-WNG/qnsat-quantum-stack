 /***********************************************************************************************//**
 *  QuantumSlot — This class represents a quantum memory slot within a quantum memory module.
 *  It extends the generic MemorySlot to store a single Qubit.
 *
 *  Each QuantumSlot is responsible for holding exactly one quantum particle
 *  together with the time at which it is stored.
 *
 *  STORED INFORMATION:
 *  - quantum_particle: the quantum particle stored in the slot
 *  - storage_time: simulation time at which the particle is stored (inherited from MemorySlot)
 *
 *  @class      QuantumSlot
 *  @author     QNSat - Umberto Paganelli (UP), umberto.paganelli@estudiantat.upc.edu
 *  @date       2026-jun-01
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#ifndef __QUANTUMSLOT_HPP__
#define __QUANTUMSLOT_HPP__

#include "dss.hpp"
#include "MemorySlot.hpp"
#include "Qubit.hpp"

#include <memory>
#include <cstdint>

class QuantumSlot : public MemorySlot {

private:
    std::shared_ptr<Qubit> saved_particle;

public:

    // used to invalidate stale discard events
    std::uint64_t version = 0;

    // store a particle in the slot
    void set_particle(std::shared_ptr<Qubit> particle);

    // retrieve and free the slot
    std::shared_ptr<Qubit> retrieve_particle();

    // get particle without removing it
    std::shared_ptr<Qubit> get_particle() const;

    //compute from the time i stored the particle, to now and return the nnew fidelity
    float get_updated_fidelity(float coherence_time) const;
    

    // reset slot
    void reset();

    // check if slot is empty
    bool is_empty() const;

private:
    void throw_empty_error() const;
};

#endif /* __QUANTUMSLOT_HPP__ */