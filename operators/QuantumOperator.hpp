 /***********************************************************************************************//**
 *  QuantumOperator — Quantum operator abstraction.
 *  Abstract base class for all quantum gate operators.
 *  Little endian convention: qubit 0 occupies the least significant bit.
 *
 *  @class      QuantumOperator
 *  @author     QNSat - David F. Marín (DFM), david.francisco.marin@estudiantat.upc.edu / Anna C. Gravenhorst (ACG),  anna.caterina.gravenhorst@estudiantat.upc.edu
 *  @date       2026-may-25
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/
 
#ifndef __QUANTUM_OPERATOR_HPP__
#define __QUANTUM_OPERATOR_HPP__
 
#include "dss.hpp"
#include "QuantumState.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <vector>
#include <cstdint>
 
// Abstract base class for all quantum gate operators.
// Child classes (CNOTGate, HGate, etc.) must implement Apply() with their specific logic.
// The protected helper ApplyUnitary() is available to all child classes.
// Measurement is intentionally excluded: callers (e.g. BSM) should use QuantumState::Measure()
// directly with the particle ID obtained from the Qubit.
class QuantumOperator
{
public:
    virtual ~QuantumOperator(void) = default;
 
    // Apply the operator to the given QuantumState on the specified target qubit indices.
    // Target indices follow the little endian convention:
    // index 0 = least significant bit of the basis state index.
    virtual void Apply(QuantumState& state, const std::vector<std::uint32_t>& targets) const = 0;
 
protected:
    // Validate that target qubit indices are within range, non-empty, and non-duplicate.
    static void ValidateTargets(const QuantumState& state, const std::vector<std::uint32_t>& targets)
    {
        if (targets.empty())
            throw std::invalid_argument("Operator requires at least one target qubit");
 
        const std::uint32_t num_qubits = state.GetNumQubits();
        std::vector<std::uint32_t> sorted = targets;
        std::sort(sorted.begin(), sorted.end());
 
        if (sorted.back() >= num_qubits)
            throw std::out_of_range("Target qubit index out of range");
 
        if (std::adjacent_find(sorted.begin(), sorted.end()) != sorted.end())
            throw std::invalid_argument("Target qubit indices must be unique");
    }
 
    // Apply a unitary matrix to specific target qubits of a QuantumState.
    // Matrix dimension must match 2^(number of targets).
    // Uses state.GetDimension() to read the total Hilbert space size from QuantumState.
    // Little endian: targets[i] maps to bit i of the local basis index.
    static void ApplyUnitary(QuantumState& state,
                             const QuantumState::ComplexMatrix& unitary,
                             const std::vector<std::uint32_t>& targets)
    {
        ValidateTargets(state, targets);
 
        const std::uint32_t target_count = static_cast<std::uint32_t>(targets.size());
        const std::uint64_t target_dim   = (1ULL << target_count);
        const std::uint64_t total_dim    = state.GetDimension(); // 2^numQubits from QuantumState
 
        if (unitary.rows() != unitary.cols() ||
            static_cast<std::uint64_t>(unitary.rows()) != target_dim)
        {
            throw std::invalid_argument("Unitary matrix dimension does not match number of targets");
        }
 
        constexpr double kSkipEps = 1e-15; //NO SE SI ES CORRECTO EVITAR AMPLITUDES NEGLIGIBLES!!
 
        const QuantumState::ComplexVector& old_state = state.GetState();
        QuantumState::ComplexVector new_state =
            QuantumState::ComplexVector::Zero(static_cast<Eigen::Index>(total_dim));
 
        for (std::uint64_t basis = 0; basis < total_dim; ++basis)
        {
            const auto amplitude = old_state(static_cast<Eigen::Index>(basis));
            if (std::abs(amplitude) < kSkipEps)
                continue;
 
            // Extract local input index from the target bits
            // Little endian: targets[i] -> bit i of local_in
            std::uint64_t local_in = 0;
            for (std::uint32_t i = 0; i < target_count; ++i)
            {
                if (basis & (1ULL << targets[i]))
                    local_in |= (1ULL << i);
            }
 
            // Scatter amplitude contributions to all local output states via unitary
            for (std::uint64_t local_out = 0; local_out < target_dim; ++local_out)
            {
                const auto coeff = unitary(static_cast<Eigen::Index>(local_out),
                                           static_cast<Eigen::Index>(local_in));
                if (std::abs(coeff) < kSkipEps)
                    continue;
 
                // Rebuild full basis index with updated target bits
                // Little endian: bit i of local_out -> targets[i] of new_basis
                std::uint64_t new_basis = basis;
                for (std::uint32_t i = 0; i < target_count; ++i)
                {
                    if (local_out & (1ULL << i))
                        new_basis |=  (1ULL << targets[i]);
                    else
                        new_basis &= ~(1ULL << targets[i]);
                }
                new_state(static_cast<Eigen::Index>(new_basis)) += coeff * amplitude;
            }
        }
 
        // SetState handles Normalize() and UpdateBellPairType() internally
        state.SetState(new_state);
    }
};
 
#endif /* __QUANTUM_OPERATOR_HPP__ */
