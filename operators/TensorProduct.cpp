/***********************************************************************************************//**
 *  TensorProduct implementation.
 *  @class      TensorProduct
 *  @author     QNSat - David F. Marín (DFM), david.francisco.marin@estudiantat.upc.edu / Anna C. Gravenhorst (ACG),  anna.caterina.gravenhorst@estudiantat.upc.edu
 *  @date       2026-may-25
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#include "TensorProduct.hpp"
#include <limits>

TensorProductResult TensorProduct(const QuantumState& stateAB,
                                  const QuantumState& stateCD,
                                  std::uint64_t particle_id_b,
                                  std::uint64_t particle_id_c)
{
    // Find index of B inside state(AB)
    const QuantumState::tuple_list& listAB = stateAB.GetParticleList();
    std::uint32_t idx_b = std::numeric_limits<std::uint32_t>::max();
    for (std::uint32_t i = 0; i < static_cast<std::uint32_t>(listAB.size()); ++i)
    {
        if (std::get<0>(listAB[i]) == particle_id_b) { idx_b = i; break; }
    }
    if (idx_b == std::numeric_limits<std::uint32_t>::max())
        throw std::invalid_argument("TensorProduct: particle_id_b not found in stateAB");

    // Find index of C inside state(CD)
    const QuantumState::tuple_list& listCD = stateCD.GetParticleList();
    std::uint32_t idx_c = std::numeric_limits<std::uint32_t>::max();
    for (std::uint32_t i = 0; i < static_cast<std::uint32_t>(listCD.size()); ++i)
    {
        if (std::get<0>(listCD[i]) == particle_id_c) { idx_c = i; break; }
    }
    if (idx_c == std::numeric_limits<std::uint32_t>::max())
        throw std::invalid_argument("TensorProduct: particle_id_c not found in stateCD");

    // Compute indices in the combined state 
    // state(AB) occupies low bits  - B keeps its index
    // state(CD) occupies high bits - C is offset by stateAB.GetNumQubits()
    const std::uint32_t n          = stateAB.GetNumQubits();
    const std::uint32_t idx_b_comb = idx_b;
    const std::uint32_t idx_c_comb = idx_c + n;

    // Build combined tuple list (stateAB first, then stateCD)
    // weak_ptrs are copied as-is — they already point to the correct Qubit objects
    QuantumState::tuple_list combined_list;
    combined_list.reserve(listAB.size() + listCD.size());
    combined_list.insert(combined_list.end(), listAB.begin(), listAB.end());
    combined_list.insert(combined_list.end(), listCD.begin(), listCD.end());
    // Note: QuantumState constructor validates no duplicate IDs across both lists

    // Build combined state vector
    // Little endian : combined[ basis_AB | (basis_CD << n) ] = stateAB[basis_AB] * stateCD[basis_CD]
    const std::uint64_t dim_ab       = stateAB.GetDimension();
    const std::uint64_t dim_cd       = stateCD.GetDimension();
    const std::uint64_t dim_combined = dim_ab * dim_cd;

    const QuantumState::ComplexVector& vec_ab = stateAB.GetState();
    const QuantumState::ComplexVector& vec_cd = stateCD.GetState();

    QuantumState::ComplexVector combined_vec =
        QuantumState::ComplexVector::Zero(static_cast<Eigen::Index>(dim_combined));

    for (std::uint64_t basis_ab = 0; basis_ab < dim_ab; ++basis_ab)
    {
        const auto amp_ab = vec_ab(static_cast<Eigen::Index>(basis_ab));
        for (std::uint64_t basis_cd = 0; basis_cd < dim_cd; ++basis_cd)
        {
            const std::uint64_t combined_basis = basis_ab | (basis_cd << n);
            combined_vec(static_cast<Eigen::Index>(combined_basis)) =
                amp_ab * vec_cd(static_cast<Eigen::Index>(basis_cd));
        }
    }

    // Construct and return 
    // Fidelity defaults to 1.0 (temporary state — BSM assigns the final fidelity)
    // QuantumState constructor validates dimension and normalizes
    return TensorProductResult{
        QuantumState(std::move(combined_list), combined_vec),
        idx_b_comb,
        idx_c_comb
    };
}
