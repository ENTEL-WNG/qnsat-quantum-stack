/***********************************************************************************************//**
 *  QuantumSlot implementation.
 *  @class      QuantumSlot
 *  @author     QNSat - Umberto Paganelli (UP), umberto.paganelli@estudiantat.upc.edu
 *  @date       2026-jun-01
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#include "QuantumSlot.hpp"

#include <stdexcept>
#include <cmath>

void QuantumSlot::set_particle(std::shared_ptr<Qubit> particle)
{
    if (!particle) {
        throw std::invalid_argument(
            "Cannot store null Qubit in QuantumSlot"
        );
    }

    saved_particle = particle;
    particle->Touch();
}

std::shared_ptr<Qubit> QuantumSlot::get_particle() const
{
    if (is_empty()) {
        throw_empty_error();
    }

    return saved_particle;
}

std::shared_ptr<Qubit> QuantumSlot::retrieve_particle()
{
    if (is_empty()) {
        throw_empty_error();
    }

    auto particle = saved_particle;

    reset();

    return particle;
}

void QuantumSlot::reset()
{
    saved_particle.reset();

    // invalidate old scheduled events
    version++;
}

bool QuantumSlot::is_empty() const
{
    return saved_particle == nullptr;
}

void QuantumSlot::throw_empty_error() const
{
    throw std::runtime_error("The quantum slot is empty!");
}

float QuantumSlot::get_updated_fidelity(float coherence_time) const
{
    if (is_empty()) throw_empty_error();

    const auto& particle = saved_particle;

    double elapsed_seconds =
        (ns3::Simulator::Now() - particle->GetLastUpdateTime()).GetSeconds();

    if (elapsed_seconds <= 0.0)
        elapsed_seconds = 1e-9;

    double old_fidelity = particle->GetFidelity();

    double new_fidelity =
        old_fidelity * std::exp(-elapsed_seconds / coherence_time);

    if (new_fidelity < 0.0) new_fidelity = 0.0;
    if (new_fidelity > 1.0) new_fidelity = 1.0;

    return static_cast<float>(new_fidelity);
}