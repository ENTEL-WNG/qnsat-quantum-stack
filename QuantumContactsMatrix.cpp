#include "QuantumContactsMatrix.hpp"
#include <algorithm>
#include <cstdio>
#include <stdexcept>

void QuantumContactsMatrix::setMatrix(uint32_t numNodes) {
    m_size = numNodes;
    m_matrix.assign(numNodes, std::vector<std::vector<std::pair<uint64_t, uint64_t>>>(numNodes));
}

void QuantumContactsMatrix::addLink(uint32_t nodeA, uint32_t nodeB, uint64_t idA, uint64_t idB) {
    if (nodeA >= m_size || nodeB >= m_size) {
        return;
    }
    m_matrix[nodeA][nodeB].emplace_back(idA, idB);
}

void QuantumContactsMatrix::removeLink(uint32_t nodeA, uint32_t nodeB, uint64_t idA, uint64_t idB) {
    if (nodeA >= m_size || nodeB >= m_size) {
        return;
    }
    auto& links = m_matrix[nodeA][nodeB];
    auto it = std::remove_if(links.begin(), links.end(), [&](const std::pair<uint64_t, uint64_t>& link) {
        return link.first == idA && link.second == idB;
    });
    if (it != links.end()) {
        links.erase(it, links.end());
    }
}

void QuantumContactsMatrix::updateLink(uint32_t nodeOrig, uint32_t nodeDest, uint64_t idA, uint64_t idB) {
    if (nodeOrig >= m_size || nodeDest >= m_size) {
        return;
    }

    bool linkFound = false;
    uint32_t nodeE = 0;

    for (uint32_t i = 0; i < m_size; ++i) {
        auto& links = m_matrix[nodeOrig][i];
        for (const auto& link : links) {
            if (link.first == idA && link.second == idB) {
                linkFound = true;
                nodeE = i;
                break;
            }
        }
        if (linkFound) {
            break;
        }
    }

    if (linkFound) {
        removeLink(nodeOrig, nodeE, idA, idB);
        addLink(nodeOrig, nodeDest, idA, idB);
    } else {
        std::printf("Link not found\n");
    }
}

const std::vector<std::pair<uint64_t, uint64_t>>& QuantumContactsMatrix::getLinks(uint32_t nodeA, uint32_t nodeB) const {
    if (nodeA >= m_size || nodeB >= m_size) {
        throw std::invalid_argument(" Invalid node indices");;
    }
    return m_matrix[nodeA][nodeB];
}

