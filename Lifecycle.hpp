/***********************************************************************************************//**
 *  Lifecycle — journal extension E7: per-pair lifecycle event log.
 *
 *  When enabled (off by default, so pre-journal dumps stay bit-identical), every quantum-stack
 *  decision point writes one kvres row with agent "<node>.lifecycle" and key "pair_event"; the
 *  simulation time is the row's time column. Particle ids are written as 64-bit integers. The rows
 *  are joined offline per pair by journal/lifecycle.py (CSV export).
 *
 *  File sink (OpenSink, scenario flag --lifecycle-file): every pair_event row, including the
 *  consume/request rows that are written regardless of Enabled(), goes instead to a gzip-compressed
 *  file in the layout of a kvres dump (seq, time, keyname, value, agent; tab-separated, no
 *  header), bypassing MySQL. Without the sink nothing changes. Rows holding a non-finite double
 *  are skipped, as the database path drops them (Infinity/NaN are not JSON).
 *
 *  Events (field "ev"):
 *    birth          pair generated at a source; pid = kept half, partner = sent half, f, remote
 *    birth_drop     pair generated but the local half could not be stored (memory full/efficiency)
 *    flight         photon attempt on an optical contact; pid, dst, feasible, delivered, eta, p
 *    mem_store      half stored; pid, f, occ (used slots), slots
 *    mem_store_fail half not stored (no slot / storage efficiency); pid, occ
 *    mem_out        half leaves memory; pid, reason, f, age (storage time), occ
 *                     reasons: retrieve | retrieve_lowF | retrieve_fail | discard_lowF | remove
 *    link_up        success herald consumed by the source; pid (local), partner (remote)
 *    timeout        stop-and-wait timeout fired; pid (local half, if any)
 *    swap           BSM at a repeater; b, c (local), rb, rc (remote), f, ok
 *    herald_tx      herald handed to the classical stack; type, pid (source particle), dst
 *    herald_rx      herald dispatched at the receiver; type, pid, src, age (= rx - tx), i.e. the
 *                   age of information the receiving decision acts on
 **************************************************************************************************/

#ifndef __QNSAT_LIFECYCLE_HPP__
#define __QNSAT_LIFECYCLE_HPP__

#include "Database.hpp"
#include "TimeUtils.hpp"

#include <rapidjson/stringbuffer.h>
#include <rapidjson/writer.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

namespace Lifecycle {

inline bool& Enabled() { static bool e = false; return e; }

/* Phase 1 (M10): --lifecycle-log=2 keeps Enabled() but drops the per-attempt rows (birth, birth_drop,
 * flight, attempt timeout, tagged mem_store, mem_out "timeout", mem_store_fail); they are counted in
 * Phase1::Link() instead and written as time-series / per-pass rows. Verbose() = level 1. */
inline bool& Verbose() { static bool v = true; return v; }
inline bool  PerAttempt() { return Enabled() && Verbose(); }

inline FILE*& Sink() { static FILE* f = nullptr; return f; }
inline uint64_t& SinkSeq() { static uint64_t n = 0; return n; }

/* Streams the rows through gzip into `path`. Returns false if the pipe cannot be opened. */
inline bool OpenSink(const std::string& path)
{
    if (path.empty() || path.find('\'') != std::string::npos) return false;
    Sink() = popen(("gzip -c > '" + path + "'").c_str(), "w");
    return Sink() != nullptr;
}

/* Closes the sink; true when every write succeeded and gzip exited with status 0. */
inline bool CloseSink()
{
    if (!Sink()) return true;
    const bool wok = !ferror(Sink());
    const int st = pclose(Sink());
    Sink() = nullptr;
    return wok && st == 0;
}

/* Builds one JSON row and stores it when the temporary goes out of scope:
 *   if (Lifecycle::Enabled()) Lifecycle::Event(node, "birth").u64("pid", id).dbl("f", f); */
class Event {
public:
    Event(uint32_t node, const char* ev) : m_node(node), m_w(m_buf)
    {
        m_w.StartObject();
        m_w.Key("ev");   m_w.String(ev);
        m_w.Key("node"); m_w.Uint(node);
    }
    ~Event()
    {
        m_w.EndObject();
        if (FILE* f = Sink()) {
            if (m_finite && !Database::DroppedKeys().count("pair_event"))
                fprintf(f, "%llu\t%.15g\tpair_event\t%s\t%u.lifecycle\n",
                        static_cast<unsigned long long>(++SinkSeq()), TimeUtils::getSimulationTime(),
                        m_buf.GetString(), m_node);
            return;
        }
        Database::get().storeKeyValue(std::to_string(m_node) + ".lifecycle", std::string("pair_event"),
                                      std::string(m_buf.GetString()));
    }
    Event(const Event&) = delete;
    Event& operator=(const Event&) = delete;

    Event& u64(const char* k, uint64_t v)           { m_w.Key(k); m_w.Uint64(v); return *this; }
    Event& dbl(const char* k, double v)             { m_finite &= std::isfinite(v); m_w.Key(k); m_w.Double(v); return *this; }
    Event& str(const char* k, const std::string& v) { m_w.Key(k); m_w.String(v.c_str()); return *this; }
    Event& boolean(const char* k, bool v)           { m_w.Key(k); m_w.Bool(v); return *this; }

private:
    uint32_t m_node;
    bool m_finite = true;
    rapidjson::StringBuffer m_buf;
    rapidjson::Writer<rapidjson::StringBuffer> m_w;
};

} // namespace Lifecycle

#endif /* __QNSAT_LIFECYCLE_HPP__ */
