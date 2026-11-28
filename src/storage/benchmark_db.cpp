// src/storage/benchmark_db.cpp
#include "storage/benchmark_db.hpp"

#include <sqlite3.h>
#include <nlohmann/json.hpp>

#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace nbody::storage {

std::string BenchmarkDB::current_utc_iso8601() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t tt = std::chrono::system_clock::to_time_t(now);
    std::tm utc_tm{};
#ifdef _WIN32
    gmtime_s(&utc_tm, &tt);
#else
    gmtime_r(&tt, &utc_tm);
#endif
    std::ostringstream oss;
    oss << std::put_time(&utc_tm, "%Y-%m-%dT%H:%M:%SZ");
    return oss.str();
}

BenchmarkDB::BenchmarkDB(const std::string &db_path) {
    try {
        std::filesystem::path p(db_path);
        if (p.has_parent_path()) {
            std::filesystem::create_directories(p.parent_path());
        }
    } catch (...) {
        // Ignore directory creation errors; sqlite3_open will report if invalid
    }

    if (sqlite3_open(db_path.c_str(), &db_) != SQLITE_OK) {
        last_error_ = db_ ? sqlite3_errmsg(db_) : "Failed to open SQLite database";
        if (db_) {
            sqlite3_close(db_);
            db_ = nullptr;
        }
        return;
    }

    init_schema();
}

BenchmarkDB::~BenchmarkDB() {
    if (db_) {
        sqlite3_close(db_);
        db_ = nullptr;
    }
}

bool BenchmarkDB::init_schema() {
    if (!db_) return false;
    const char *sql = R"SQL(
        CREATE TABLE IF NOT EXISTS benchmark_runs (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            timestamp_utc TEXT NOT NULL,
            backend TEXT NOT NULL,
            ic_type TEXT NOT NULL,
            n INTEGER NOT NULL,
            steps INTEGER NOT NULL,
            threads INTEGER NOT NULL,
            dt REAL NOT NULL,
            eps REAL NOT NULL,
            seed INTEGER NOT NULL,
            wall_time_s REAL NOT NULL,
            speedup REAL NOT NULL,
            steps_per_s REAL NOT NULL,
            interactions_per_s REAL NOT NULL,
            rel_energy_drift REAL NOT NULL,
            momentum_drift REAL NOT NULL,
            final_hash TEXT NOT NULL,
            null_messages INTEGER NOT NULL DEFAULT 0,
            rollbacks INTEGER NOT NULL DEFAULT 0,
            anti_messages INTEGER NOT NULL DEFAULT 0,
            speculative_events INTEGER NOT NULL DEFAULT 0,
            snapshots_saved INTEGER NOT NULL DEFAULT 0,
            fossil_collected INTEGER NOT NULL DEFAULT 0
        );
    )SQL";

    char *err_msg = nullptr;
    if (sqlite3_exec(db_, sql, nullptr, nullptr, &err_msg) != SQLITE_OK) {
        last_error_ = err_msg ? err_msg : "Schema init error";
        sqlite3_free(err_msg);
        return false;
    }
    return true;
}

bool BenchmarkDB::insert_record(const BenchmarkRecord &rec) {
    if (!db_) return false;

    const char *sql = R"SQL(
        INSERT INTO benchmark_runs (
            timestamp_utc, backend, ic_type, n, steps, threads,
            dt, eps, seed, wall_time_s, speedup, steps_per_s, interactions_per_s,
            rel_energy_drift, momentum_drift, final_hash,
            null_messages, rollbacks, anti_messages, speculative_events,
            snapshots_saved, fossil_collected
        ) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?);
    )SQL";

    sqlite3_stmt *stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        last_error_ = sqlite3_errmsg(db_);
        return false;
    }

    const std::string ts = rec.timestamp_utc.empty() ? current_utc_iso8601() : rec.timestamp_utc;
    sqlite3_bind_text(stmt, 1, ts.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, rec.backend.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, rec.ic_type.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 4, static_cast<sqlite3_int64>(rec.n));
    sqlite3_bind_int64(stmt, 5, static_cast<sqlite3_int64>(rec.steps));
    sqlite3_bind_int(stmt, 6, rec.threads);
    sqlite3_bind_double(stmt, 7, rec.dt);
    sqlite3_bind_double(stmt, 8, rec.eps);
    sqlite3_bind_int64(stmt, 9, static_cast<sqlite3_int64>(rec.seed));
    sqlite3_bind_double(stmt, 10, rec.wall_time_s);
    sqlite3_bind_double(stmt, 11, rec.speedup);
    sqlite3_bind_double(stmt, 12, rec.steps_per_s);
    sqlite3_bind_double(stmt, 13, rec.interactions_per_s);
    sqlite3_bind_double(stmt, 14, rec.rel_energy_drift);
    sqlite3_bind_double(stmt, 15, rec.momentum_drift);
    sqlite3_bind_text(stmt, 16, rec.final_hash.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 17, static_cast<sqlite3_int64>(rec.null_messages));
    sqlite3_bind_int64(stmt, 18, static_cast<sqlite3_int64>(rec.rollbacks));
    sqlite3_bind_int64(stmt, 19, static_cast<sqlite3_int64>(rec.anti_messages));
    sqlite3_bind_int64(stmt, 20, static_cast<sqlite3_int64>(rec.speculative_events));
    sqlite3_bind_int64(stmt, 21, static_cast<sqlite3_int64>(rec.snapshots_saved));
    sqlite3_bind_int64(stmt, 22, static_cast<sqlite3_int64>(rec.fossil_collected));

    const bool ok = (sqlite3_step(stmt) == SQLITE_DONE);
    if (!ok) {
        last_error_ = sqlite3_errmsg(db_);
    }
    sqlite3_finalize(stmt);
    return ok;
}

std::vector<BenchmarkRecord> BenchmarkDB::load_recent(int limit) const {
    std::vector<BenchmarkRecord> rows;
    if (!db_) return rows;

    const char *sql = R"SQL(
        SELECT id, timestamp_utc, backend, ic_type, n, steps, threads,
               dt, eps, seed, wall_time_s, speedup, steps_per_s, interactions_per_s,
               rel_energy_drift, momentum_drift, final_hash,
               null_messages, rollbacks, anti_messages, speculative_events,
               snapshots_saved, fossil_collected
        FROM benchmark_runs
        ORDER BY id DESC
        LIMIT ?;
    )SQL";

    sqlite3_stmt *stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        return rows;
    }

    sqlite3_bind_int(stmt, 1, limit);

    auto col_str = [&](int col) -> std::string {
        const unsigned char *txt = sqlite3_column_text(stmt, col);
        return txt ? reinterpret_cast<const char *>(txt) : "";
    };

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        BenchmarkRecord r;
        r.id = sqlite3_column_int64(stmt, 0);
        r.timestamp_utc = col_str(1);
        r.backend = col_str(2);
        r.ic_type = col_str(3);
        r.n = static_cast<std::size_t>(sqlite3_column_int64(stmt, 4));
        r.steps = static_cast<std::size_t>(sqlite3_column_int64(stmt, 5));
        r.threads = sqlite3_column_int(stmt, 6);
        r.dt = sqlite3_column_double(stmt, 7);
        r.eps = sqlite3_column_double(stmt, 8);
        r.seed = static_cast<uint64_t>(sqlite3_column_int64(stmt, 9));
        r.wall_time_s = sqlite3_column_double(stmt, 10);
        r.speedup = sqlite3_column_double(stmt, 11);
        r.steps_per_s = sqlite3_column_double(stmt, 12);
        r.interactions_per_s = sqlite3_column_double(stmt, 13);
        r.rel_energy_drift = sqlite3_column_double(stmt, 14);
        r.momentum_drift = sqlite3_column_double(stmt, 15);
        r.final_hash = col_str(16);
        r.null_messages = static_cast<uint64_t>(sqlite3_column_int64(stmt, 17));
        r.rollbacks = static_cast<uint64_t>(sqlite3_column_int64(stmt, 18));
        r.anti_messages = static_cast<uint64_t>(sqlite3_column_int64(stmt, 19));
        r.speculative_events = static_cast<uint64_t>(sqlite3_column_int64(stmt, 20));
        r.snapshots_saved = static_cast<uint64_t>(sqlite3_column_int64(stmt, 21));
        r.fossil_collected = static_cast<uint64_t>(sqlite3_column_int64(stmt, 22));
        rows.push_back(std::move(r));
    }

    sqlite3_finalize(stmt);
    return rows;
}

bool BenchmarkDB::clear_all() {
    if (!db_) return false;
    char *err = nullptr;
    if (sqlite3_exec(db_, "DELETE FROM benchmark_runs;", nullptr, nullptr, &err) != SQLITE_OK) {
        last_error_ = err ? err : "Clear error";
        sqlite3_free(err);
        return false;
    }
    return true;
}

bool BenchmarkDB::export_json(const std::string &json_path, int limit) const {
    const auto rows = load_recent(limit);
    nlohmann::json arr = nlohmann::json::array();
    for (const auto &r : rows) {
        arr.push_back({
            {"id", r.id},
            {"timestamp_utc", r.timestamp_utc},
            {"backend", r.backend},
            {"ic_type", r.ic_type},
            {"n", r.n},
            {"steps", r.steps},
            {"threads", r.threads},
            {"dt", r.dt},
            {"eps", r.eps},
            {"seed", r.seed},
            {"wall_time_s", r.wall_time_s},
            {"speedup", r.speedup},
            {"steps_per_s", r.steps_per_s},
            {"interactions_per_s", r.interactions_per_s},
            {"rel_energy_drift", r.rel_energy_drift},
            {"momentum_drift", r.momentum_drift},
            {"final_hash", r.final_hash},
            {"pdes", {
                {"null_messages", r.null_messages},
                {"rollbacks", r.rollbacks},
                {"anti_messages", r.anti_messages},
                {"speculative_events", r.speculative_events},
                {"snapshots_saved", r.snapshots_saved},
                {"fossil_collected", r.fossil_collected}
            }}
        });
    }

    try {
        std::filesystem::path p(json_path);
        if (p.has_parent_path()) {
            std::filesystem::create_directories(p.parent_path());
        }
        std::ofstream out(json_path);
        if (!out.is_open()) return false;
        out << arr.dump(2) << '\n';
        return true;
    } catch (...) {
        return false;
    }
}

} // namespace nbody::storage
