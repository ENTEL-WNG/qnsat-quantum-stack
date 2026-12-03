#ifndef QUANTUM_CONTACTS_MATRIX_HPP
#define QUANTUM_CONTACTS_MATRIX_HPP

#include <vector>
#include <cstdint>
#include <utility>


// !! -> Implementation in other layers pending - for future use <- !!
class QuantumContactsMatrix {
public:
    QuantumContactsMatrix() = default;
    void setMatrix(uint32_t numNodes);
    void addLink(uint32_t nodeA, uint32_t nodeB, uint64_t idA, uint64_t idB);
    void removeLink(uint32_t nodeA, uint32_t nodeB, uint64_t idA, uint64_t idB);
    void updateLink(uint32_t nodeOrig, uint32_t nodeDest, uint64_t idA, uint64_t idB);
    const std::vector<std::pair<uint64_t, uint64_t>>& getLinks(uint32_t nodeA, uint32_t nodeB) const;

private:
    uint32_t m_size{0};
    std::vector<std::vector<std::vector<std::pair<uint64_t, uint64_t>>>> m_matrix;
    static const std::vector<std::pair<uint64_t, uint64_t>> s_emptyLinks;
};

#endif // QUANTUM_CONTACTS_MATRIX_HPP 









