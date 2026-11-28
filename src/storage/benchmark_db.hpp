// src/storage/benchmark_db.hpp
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

struct sqlite3;

namespace nbody::storage {

struct BenchmarkRecord {
    int64_t id = 0;
    std::string timestamp_utc;
    std::string backend;      // seq, omp, cmb, timewarp, hybrid
    std::string ic_type;      // plummer, two_clusters, uniform, file
    std::size_t n = 0;
    std::size_t steps = 0;
    int threads = 1;
    double dt = 0.0;
    double eps = 0.0;
    uint64_t seed = 0;
    double wall_time_s = 0.0;
    double speedup = 1.0;
    double steps_per_s = 0.0;
    double interactions_per_s = 0.0;
    double rel_energy_drift = 0.0;
    double momentum_drift = 0.0;
    std::string final_hash;
    uint64_t null_messages = 0;
    uint64_t rollbacks = 0;
    uint64_t anti_messages = 0;
    uint64_t speculative_events = 0;
    uint64_t snapshots_saved = 0;
    uint64_t fossil_collected = 0;
};

// Persista rulari de benchmark si metrici PDES intr-o baza de date SQLite3 locala.
class BenchmarkDB {
public:
    explicit BenchmarkDB(const std::string &db_path = "results/benchmarks.db");
    ~BenchmarkDB();

    BenchmarkDB(const BenchmarkDB &) = delete;
    BenchmarkDB &operator=(const BenchmarkDB &) = delete;

    [[nodiscard]] bool is_open() const noexcept { return db_ != nullptr; }
    [[nodiscard]] const std::string &last_error() const noexcept { return last_error_; }

    bool insert_record(const BenchmarkRecord &rec);
    std::vector<BenchmarkRecord> load_recent(int limit = 100) const;
    bool clear_all();
    bool export_json(const std::string &json_path, int limit = 200) const;

    static std::string current_utc_iso8601();

private:
    bool init_schema();

    sqlite3 *db_ = nullptr;
    std::string last_error_;
};

} // namespace nbody::storage
