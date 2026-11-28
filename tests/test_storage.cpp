// tests/test_storage.cpp
#include <gtest/gtest.h>
#include <filesystem>
#include "storage/benchmark_db.hpp"
#include "storage/preset_io.hpp"

using nbody::storage::BenchmarkDB;
using nbody::storage::BenchmarkRecord;
using nbody::storage::SimPreset;

TEST(StorageValidation, SQLiteInsertLoadAndJsonExport) {
    const std::string db_path = "results/test_unit_benchmarks.db";
    const std::string json_path = "results/test_unit_report.json";
    std::filesystem::remove(db_path);
    std::filesystem::remove(json_path);

    {
        BenchmarkDB db(db_path);
        ASSERT_TRUE(db.is_open()) << db.last_error();

        BenchmarkRecord rec;
        rec.backend = "timewarp";
        rec.ic_type = "plummer";
        rec.n = 500;
        rec.steps = 40;
        rec.threads = 4;
        rec.dt = 0.001;
        rec.eps = 0.025;
        rec.seed = 42;
        rec.wall_time_s = 0.123;
        rec.speedup = 1.85;
        rec.steps_per_s = 325.2;
        rec.interactions_per_s = 8.1e7;
        rec.rel_energy_drift = 1e-7;
        rec.momentum_drift = 1e-16;
        rec.final_hash = "0x123456789abcdef0";
        rec.rollbacks = 12;
        rec.anti_messages = 4;
        rec.speculative_events = 15;

        ASSERT_TRUE(db.insert_record(rec)) << db.last_error();

        const auto rows = db.load_recent(10);
        ASSERT_EQ(rows.size(), 1u);
        EXPECT_EQ(rows[0].backend, "timewarp");
        EXPECT_EQ(rows[0].n, 500u);
        EXPECT_EQ(rows[0].rollbacks, 12u);
        EXPECT_EQ(rows[0].final_hash, "0x123456789abcdef0");
        EXPECT_NEAR(rows[0].speedup, 1.85, 1e-9);

        ASSERT_TRUE(db.export_json(json_path, 10));
        EXPECT_TRUE(std::filesystem::exists(json_path));
    }

    std::filesystem::remove(db_path);
    std::filesystem::remove(json_path);
}

TEST(StorageValidation, JsonPresetSaveAndLoadRoundTrip) {
    const std::string path = "results/test_unit_preset.json";
    std::filesystem::remove(path);

    SimPreset original;
    original.name = "Unit Test Galaxy";
    original.ic_type = "two_clusters";
    original.backend = "hybrid";
    original.n = 750;
    original.dt = 0.0015;
    original.eps = 0.04;
    original.G = 1.0;
    original.seed = 999;
    original.threads = 8;
    original.lp_x = 4;
    original.lp_y = 2;
    original.hybrid_window = 5;
    original.adaptive_window = false;

    ASSERT_TRUE(nbody::storage::save_preset_json(original, path));
    const auto loaded = nbody::storage::load_preset_json(path);
    ASSERT_TRUE(loaded.has_value());

    EXPECT_EQ(loaded->name, original.name);
    EXPECT_EQ(loaded->ic_type, original.ic_type);
    EXPECT_EQ(loaded->backend, original.backend);
    EXPECT_EQ(loaded->n, original.n);
    EXPECT_DOUBLE_EQ(loaded->dt, original.dt);
    EXPECT_EQ(loaded->seed, original.seed);
    EXPECT_EQ(loaded->lp_x, original.lp_x);
    EXPECT_EQ(loaded->lp_y, original.lp_y);
    EXPECT_EQ(loaded->hybrid_window, original.hybrid_window);
    EXPECT_EQ(loaded->adaptive_window, original.adaptive_window);

    std::filesystem::remove(path);
}
