# QNSat - A satellite quantum network simulator

> **Academic project.** QNSat is an academic project developed for research and
> educational purposes within the framework of quantum satellite communications.
> It is a proof-of-concept simulator: results are not validated for production
> use, and no flight hardware or real mission is involved.

`quantum_stack` is the quantum networking module of the **QNSat** project.

It is a C++ library built on [ns-3](https://www.nsnam.org/) that adds quantum communication
capabilities to the [DSS-SIM](https://gitlab.i2cat.net/areas/space-comms/DSSS/dss-sim) simulator
(Distributed Satellite System Simulator): generation and storage of entangled qubit pairs, heralded
entanglement distribution over optical satellite links, entanglement swapping at repeater nodes, and
quantum teleportation between end nodes.

It is **not** a standalone program: the library is compiled into a DSS-SIM scenario, which instantiates the
applications and objects described below on the simulated nodes and drives the mission timeline.

---

## Team

QNSat is developed by the authors of the project paper:

- Joan A. Ruiz-de-Azua (corresponding author) - ja.ruiz.de.azua@upc.edu
- Gerard García
- Antoine Quetineau
- Roger Méndez
- Paula Martínez
- Umberto Paganelli
- Anna Caterina Gravenhorst
- David F. Marín
- Pol Gálvez

Department of Network Engineering, Universitat Politècnica de Catalunya - BarcelonaTech (UPC), Barcelona, Spain.

---

## Table of contents

- [Architecture overview](#architecture-overview)
- [Module and class reference](#module-and-class-reference)
  - [`particle/` — quantum physics core](#particle--quantum-physics-core)
  - [`memory/` — quantum and classical storage](#memory--quantum-and-classical-storage)
  - [`linkAndNetwork/` — optical link layer](#linkandnetwork--optical-link-layer)
  - [`heralds/` — classical heralding](#heralds--classical-heralding)
  - [`swapping/` — entanglement swapping](#swapping--entanglement-swapping)
  - [`teleportation/` — quantum teleportation](#teleportation--quantum-teleportation)
  - [`operators/` — quantum gates](#operators--quantum-gates)
  - [Root-level classes](#root-level-classes)
- [End-to-end flow](#end-to-end-flow)
- [Instrumentation and journaling](#instrumentation-and-journaling)
- [Dependency with DSS-SIM](#dependency-with-dss-sim)
- [Building](#building)
- [License](#license)

---

## Architecture overview

Each simulated node aggregates a small stack of ns-3 objects:

```
            ┌─────────────────────────────┐
            │   SwappingCoordinator       │  repeaters only
            │   TeleportationClient/Server│  end nodes
            ├─────────────────────────────┤
            │   HeraldingProcessor        │  classical heralds (TCP/UDP)
            ├─────────────────────────────┤
            │   OpticalCoordinator        │  entanglement attempts
            │   Transducer                │  optical channel → memory bridge
            ├─────────────────────────────┤
            │   QuantumMemory             │  qubit slots + fidelity decay
            │   QuantumLinkTracker        │  entanglement bookkeeping
            ├─────────────────────────────┤
            │   Qubit (ns3::Packet)       │  flying photons
            │   OpticalSpaceNetDevice     │  provided by DSS-SIM
            └─────────────────────────────┘
```

Entanglement is established in a stop-and-wait (or parallel) attempt loop driven by `OpticalCoordinator`,
confirmed by classical heralds routed through `HeraldingProcessor`, stored in `QuantumMemory`, and consumed
either by `SwappingCoordinator` (extending entanglement hop by hop) or by the teleportation applications.

---

## Module and class reference

### `particle/` — quantum physics core

| Class | Description |
|---|---|
| `QuantumState` | n-dimensional quantum state (Eigen state vector) shared by all entangled partners. Holds the amplitudes, the fidelity, the list of entangled particles and the detected `BellPairType` (`PHI_PLUS`, `PHI_MINUS`, `PSI_PLUS`, `PSI_MINUS`). |
| `Qubit` | One particle (half of a possible entangled pair). Derives from both `ns3::Object`/`ns3::Packet` — the `Packet` base is what lets a qubit fly through an optical net device like any other payload. Carries a unique 64-bit particle id, the owning node, its `QuantumState`, fidelity and last-update time. Supports measurement (`observe()`), collapse, and partner lookup. |
| `NoiseModel` | Journal extension E2: Bell-diagonal (Werner-parameter) bookkeeping of stored pairs. Tracks the probabilities of Pauli errors `{I, X, Z, Y}` relative to the ideal Bell type. Three decay models selectable globally: `LEGACY` (fidelity multiplied by `exp(-dt/T)`), `DEPOLARISING` and `DEPHASING` (both exact for Bell-diagonal states). Also implements the error composition rule applied when swapping two Bell-diagonal states. |
| `EntanglementSource` | Factory of random Bell pairs on demand (`randomBellPair()` builds the state through quantum gates; `fastRandomBellPair()` / `fastCreateBellPair()` set the state vector directly for efficiency). |
| `QubitSource` | Factory of standalone qubits in a random state. |

### `memory/` — quantum and classical storage

| Class | Description |
|---|---|
| `Memory` | Abstract base (ns-3 `Object`): fixed number of slots, availability accounting, `reset()`. |
| `QuantumMemory` | Slot-based storage of `Qubit` halves. Features: tag-based partitioning of the slot pool (`SetPartition`), per-slot fidelity decay with a discard threshold (`SetDiscardThreshold`), scheduled discards, removal callback (`SetRemovalCallback`, used to fire discard heralds), slot-freed callback (used by the optical coordinator), and retrieval by particle id. Every store/removal/consumption is journaled (see [Instrumentation](#instrumentation-and-journaling)). |
| `ClassicalMemory` | Slot-based storage of `Bit` objects, mirroring `QuantumMemory` for the classical domain. |
| `MemorySlot` / `QuantumSlot` / `BitSlot` | Slot containers for the generic, quantum and classical memories. |
| `Bit` | Classical bit with an id and a value. |

### `linkAndNetwork/` — optical link layer

| Class | Description |
|---|---|
| `OpticalCoordinator` | ns-3 `Application` that manages entanglement-generation sessions towards each remote node. Supports two modes: **stop-and-wait** (one attempt in flight, RTO timeout, retry) and **parallel** (several tagged attempts in flight, `SetParallelMode`). Finds the node's free `OpticalSpaceNetDevice` per wavelength, keeps pending contacts, and paces attempts. On success it notifies the tracker and the heralding processor; on timeout it cleans up and retries. |
| `Transducer` | Bridge between the optical channel and the quantum memory layer, aggregated to the node. On a successful qubit reception, `ReceiveQubit()` applies the success-probability and fidelity gates, stores the qubit in the node's `QuantumMemory`, and fires the success trace, which is auto-wired (via `NotifyNewAggregate()` + `TryWireCallbacks()`) to: 1) `QuantumLinkTracker::createEntry`, 2) a success herald emission, and 3) an entanglement-swapping attempt on repeater nodes. |

### `heralds/` — classical heralding

| Class | Description |
|---|---|
| `HeraldingProcessor` | ns-3 `Application` (TCP/UDP, default port 5555) that sends and receives the classical heralds that confirm entanglement events. Three herald types (`HeraldType`): `QUBIT_RETRIEVED` (success), `QUBIT_DISCARDED` (partner's half was discarded, e.g. low fidelity) and `QUBIT_SWAPPED` (partner re-mapped after a swap, carrying the new partner IP, new particle id and resulting Bell type). Supports: per-peer line-of-sight pass windows (`SetLinkWindows`) with one TCP connection per window, per-peer FIFO queues with TCP acknowledgement tracking, receive deduplication, detailed TCP/network counters (`TcpStats`, `NetStats`), and two idealisations: B0 abstract network mode (bypass the ns-3 stack with a fixed delay) and extra receive-side delay (E3, emulates e.g. a GEO relay). |
| `HeraldHeader` | Wire format of a herald: type, source node id, source particle id, and — for swap heralds — the new partner IP, new particle id and Bell pair type. |

### `swapping/` — entanglement swapping

| Class | Description |
|---|---|
| `SwappingCoordinator` | Repeater logic (ns-3 `Application`, fully event-driven). `AttemptSwap()` looks for two stored halves whose remote partners can be combined (`FindCandidatePair`), retrieves them (`TryRetrieve`), performs the Bell-State Measurement, and on success notifies both remote nodes with swap heralds so they re-map their entanglement partners (`ExecuteSwap`). Falls back to replacement candidates (`FindReplacement`) and discards unusable halves (`DiscardHalf`). Configurable BSM fidelity threshold and efficiency. Swap outcomes are journaled (`recordSwap`). |

### `teleportation/` — quantum teleportation

| Class | Description |
|---|---|
| `TeleportationClient` | Sender role (ns-3 `Application`). Connects over TCP to the server, performs a Bell-State Measurement on the qubit to teleport and its local half of the shared entangled pair, and transmits the two classical correction bits in a `ClassicalMessage`. |
| `TeleportationServer` | Receiver role. Accepts the TCP connection, extracts the `ClassicalMessage`, and applies the corresponding `PauliCorrection` to its half of the entangled pair, reconstructing the teleported state. |
| `TeleportationProtocol` | Protocol-level helpers (pair validation is currently a stub that always returns `true`). |
| `TeleportationRequest` / `ClassicalMessage` | Value objects: the teleportation request, and the serialised pair of correction bits with source/destination ids. |

### `operators/` — quantum gates

| Class | Description |
|---|---|
| `QuantumOperator` | Abstract base for all gate operators (little-endian convention: qubit 0 is the least significant bit). Target validation, unitary application. |
| `HadamardGate`, `CnotGate` | Single-qubit Hadamard and two-qubit CNOT, used to build Bell states and within the BSM circuit. |
| `PauliCorrection` | Applies the I/X/Z/Y correction selected by the two classical bits received during teleportation. |
| `TensorProduct` | Composes states of independent subsystems into the joint state. |

### Root-level classes

| Class | Description |
|---|---|
| `QuantumLinkTracker` | Aggregated per node. Records every new entanglement (`new_entanglement`) and every removal into the DSS-SIM key-value journal, and is consulted by the swapping coordinator to find candidate pairs. |
| `QuantumContactsMatrix` | Node×node contact bookkeeping (implementation pending — reserved for future use). |
| `BellStateMeasurement` | BSM used by both swapping and teleportation. Instant action (does not advance simulation time). Automatically detects the protocol mode from the input dimensions: swapping (two 2-qubit inputs) or teleportation (1-qubit control + 2-qubit target). Built on `Qubit`, `QuantumState`, `TensorProduct`, `CnotGate` and `HadamardGate`. |
| `Lifecycle` | Journal extension E7: optional per-pair event log (see [Instrumentation](#instrumentation-and-journaling)). |

---

## End-to-end flow

1. **birth** — an `EntanglementSource` creates a Bell pair; one half is kept, the other is sent.
2. **flight** — the flying `Qubit` (an `ns3::Packet`) traverses the `OpticalSpaceNetDevice`; the
   `OpticalCoordinator` keeps the attempt state and applies timeouts.
3. **reception** — the remote `Transducer` gates the reception (success probability, fidelity), stores the
   half in its `QuantumMemory` and fires the success trace.
4. **heralding** — the receiver's `HeraldingProcessor` sends a `QUBIT_RETRIEVED` herald back; the source
   consumes it (`link_up`) and both sides now hold a tracked entangled pair. Low-fidelity discards emit
   `QUBIT_DISCARDED` heralds so the partner cleans up symmetrically.
5. **swapping** — repeater nodes run `SwappingCoordinator`: BSM on two stored pairs, swap heralds to both
   ends, which re-map their partners; entanglement extends hop by hop.
6. **teleportation** — an end node's `TeleportationClient` performs the final BSM, sends the two classical
   bits, and the `TeleportationServer` applies the Pauli corrections.

Every step writes journal rows (see below), which are joined offline per pair by the journal scripts.

---

## Instrumentation and journaling

The stack writes its telemetry to the DSS-SIM key-value journal (`Database`, kvres rows) or, alternatively,
to a gzip-compressed file sink (`--lifecycle-file`) with the same layout as a kvres dump.

- **Always-on rows** — `QuantumLinkTracker` (new/remove entanglement), `QuantumMemory` (store/removal),
  swap outcomes and teleportation results, keyed per agent (e.g. `<node>.quantum_link_tracker`).
- **`Lifecycle` events (E7, off by default)** — per-pair decision-point rows with agent `<node>.lifecycle`
  and key `pair_event`: `birth`, `birth_drop`, `flight`, `mem_store`, `mem_store_fail`, `mem_out`,
  `link_up`, `timeout`, `swap`, `herald_tx`, `herald_rx`. Level 2 (`--lifecycle-log=2`) drops per-attempt
  rows and keeps aggregates, so pre-journal dumps stay bit-identical.

---

## Dependency with DSS-SIM

`quantum_stack` is a module **of** DSS-SIM, not an independent project. It is developed in its own
repository/working copy and deployed into a DSS-SIM source tree at `src/quantum_stack/`, from where the
parent build picks it up:

```cmake
# dss-sim/src/CMakeLists.txt
add_subdirectory(quantum_stack)
```

What the stack consumes from DSS-SIM:

| Dependency | Origin | Used for |
|---|---|---|
| `dss.hpp` | `src/common/` | Common precompiled header included by every module: STL + ns-3 core includes, `Log`, `StringUtils`, simulator constants. |
| `Database` | `src/simulator/database/` | Key-value journal (`storeKeyValue`, kvres rows, dropped-key bookkeeping) behind all instrumentation, including `Lifecycle`. |
| `TimeUtils` | `src/utils/` | Simulation-time access for journal timestamps. |
| `OpticalSpaceNetDevice` | `src/networking/net_devices/` | The optical transceiver net device. `OpticalCoordinator` discovers and drives it per node/wavelength; the `Transducer` receives flying qubits through it. |
| ns-3 itself | vendored/build of DSS-SIM | Applications, sockets, TCP, packets, callbacks, scheduler. The qubit-in-a-`Packet` trick relies on ns-3's packet machinery. |
| Third-party libs | resolved by DSS-SIM's CMake | Eigen (state vectors), RapidJSON (journal rows), MySQL cppconn (journal sink), GSL. |

Two structural consequences of this embedding:

- **Relative includes assume the deployed location.** Headers such as
  `#include "../networking/net_devices/OpticalSpaceNetDevice.hpp"` only resolve when this folder sits at
  `src/quantum_stack/` inside a DSS-SIM tree; building it outside one requires mirroring that layout or
  adding the parent include paths.
- **The two library targets defined here** (`quantum_stack` and `quantum_stack_test`, the latter compiled
  with the coverage flags `COVERAGE_CFLAGS`/`COVERAGE_LDFLAGS` supplied by the parent build) are consumed
  by DSS-SIM scenarios in `apps/`, which instantiate and wire the applications on each node.

Scenario-side responsibilities (outside this module): installing the applications on the nodes, configuring
link windows and optical devices, and running the DSS-SIM mission timeline.

---

## Building

Build from within a DSS-SIM tree (see its README), where this module is included as a subdirectory:

```sh
./dss-utilities.sh --build        # full build
./dss-utilities.sh --fast-build   # incremental
```

Manually:

```sh
mkdir build && cd build
cmake .. && make
```

This module's own `CMakeLists.txt` globs every `*.cpp` under this directory into the `quantum_stack`
static library (plus the coverage-instrumented `quantum_stack_test` twin), so new sources are picked up
automatically.

---

## License

This project is licensed under the [GNU General Public License, version 2](LICENSE) (GPL-2.0-only).
Any redistribution or modification of this software must comply with the terms of that license.

