#include "database.h"
#include <algorithm>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace Spino;
using Clock = std::chrono::steady_clock;
constexpr size_t rows = 5000;
constexpr size_t scans = 20;
std::map<std::string, std::vector<double>> samples;

void check(bool condition)
{
    if (!condition) throw std::runtime_error("benchmark result mismatch");
}

template<typename F>
void measure(const char *name, F run)
{
    const auto start = Clock::now();
    run();
    const auto elapsed = std::chrono::duration<double, std::milli>(Clock::now() - start);
    samples[name].push_back(elapsed.count());
}

void round_trip(const std::string &dir, const std::vector<std::string> &docs,
                const std::vector<std::string> &queries, const std::vector<std::string> &keys)
{
    const auto file = dir + "/data.db";
    const auto log = dir + "/journal";
    Database db;
    auto *col = db.get_collection("bench");
    measure("append", [&] {
        for (const auto &doc : docs) check(col->append(doc));
    });
    measure("index_build", [&] { col->create_index("number"); });
    measure("indexed_find_one", [&] {
        for (auto &q : queries) check(!col->find_one(q).empty());
    });
    measure("indexed_dom", [&] {
        for (auto &q : queries) check(col->find_one_dom(q) != nullptr);
    });
    measure("indexed_miss", [&] {
        for (size_t i = 0; i < rows; ++i) check(!col->find_one_dom("{number:-1}"));
    });
    measure("command_count", [&] {
        for (size_t i = 0; i < rows; ++i)
            check(db.execute(R"({"cmd":"count","collection":"bench"})") == R"({"r":1,"count":5000})");
    });
    measure("count_all", [&] {
        for (size_t i = 0; i < scans; ++i) check(col->find("{}")->count() == rows);
    });
    measure("scan_count", [&] {
        for (size_t i = 0; i < scans; ++i) check(col->find("{bucket:7}")->count() == rows / 10);
    });
    measure("compound_count", [&] {
        for (size_t i = 0; i < scans; ++i)
            check(col->find(R"({$and:[{bucket:7},{label:{$startsWith:"document"}}]})")->count() == rows / 10);
    });
    measure("indexed_range", [&] {
        for (size_t i = 0; i < scans; ++i)
            check(col->find("{number:{$range:[1000,1999]}}")->count() == 1000);
    });
    measure("iterate_json", [&] {
        auto cur = col->find("{}");
        size_t count = 0;
        while (cur->next()) ++count;
        check(count == rows);
    });
    measure("iterate_dom", [&] {
        auto cur = col->find("{}");
        size_t count = 0;
        while (cur->next_dom()) ++count;
        check(count == rows);
    });
    measure("update_all", [&] { check(col->update("{}", R"({"active":false})")); });
    measure("update_indexed", [&] {
        for (auto &q : queries) check(col->update(q, R"({"active":true})"));
    });
    measure("upsert", [&] {
        for (size_t i = 0; i < rows; ++i) check(col->upsert(queries[i], docs[i]));
    });
    check(col->size() == rows);
    measure("save", [&] { check(db.save(file) == FILE_ERROR_NONE); });
    measure("json_export", [&] { db.save_json(dir + "/data.json"); });
    Database loaded;
    measure("load", [&] { check(loaded.load(file) == FILE_ERROR_NONE); });
    check(loaded.get_collection("bench")->size() == rows);
    measure("drop_scanned", [&] { check(col->drop("{bucket:7}", SIZE_MAX) == rows / 10); });
    measure("drop_indexed", [&] {
        check(col->drop("{number:{$lt:1000}}", SIZE_MAX) == 900);
    });
    measure("clear", [&] { col->clear(); });
    check(col->size() == 0);
    measure("kv_insert", [&] {
        for (auto &key : keys) db.set_int_value(key, -1);
    });
    measure("kv_overwrite", [&] {
        for (size_t i = 0; i < rows; ++i) db.set_int_value(keys[i], i);
    });
    measure("kv_read", [&] {
        for (size_t i = 0; i < rows; ++i) check(db.get_int_value(keys[i]) == static_cast<int>(i));
    });
    measure("kv_has", [&] {
        for (auto &key : keys) check(db.has_key(key));
    });
    Database journaled;
    journaled.enable_journal(log);
    auto *events = journaled.get_collection("events");
    measure("journal_append", [&] {
        for (auto &doc : docs) check(events->append(doc));
    });
    journaled.disable_journal();
    Database recovered;
    recovered.enable_journal(log);
    measure("journal_replay_save", [&] { recovered.consolidate(dir + "/recovered.db"); });
    check(recovered.get_collection("events")->size() == rows);
    Database catalog;
    measure("collection_create", [&] {
        for (size_t i = 0; i < 128; ++i) catalog.get_collection(keys[i]);
    });
    measure("collection_lookup", [&] {
        for (size_t i = 0; i < rows; ++i)
            check(catalog.get_collection(keys[i % 128])->get_name() == keys[i % 128]);
    });
    measure("collection_list", [&] {
        for (size_t i = 0; i < scans; ++i) check(catalog.listCollections().size() == 128);
    });
    measure("collection_drop", [&] {
        for (size_t i = 128; i > 0; --i) catalog.drop_collection(keys[i - 1]);
    });
    check(catalog.listCollections().empty());

    auto *fresh = catalog.get_collection("insert");
    fresh->create_index("number");
    measure("upsert_insert", [&] {
        for (size_t i = 0; i < rows; ++i) check(fresh->upsert(queries[i], docs[i]));
    });
    check(fresh->size() == rows);
    measure("save_after_insert", [&] { check(catalog.save(dir + "/insert.db") == FILE_ERROR_NONE); });
    measure("index_drop", [&] { fresh->drop_index("number"); });
    check(fresh->get_indices()->size() == 1);
}
}

int main(int argc, char **argv)
{
    if (argc != 2) return 1;
    std::vector<std::string> docs, queries, keys;
    for (size_t i = 0; i < rows; ++i) {
        auto n = std::to_string(i);
        docs.push_back("{\"number\":" + n + ",\"bucket\":" + std::to_string(i % 10) +
                       ",\"label\":\"document number " + n + "\",\"active\":true}");
        queries.push_back("{number:" + n + "}");
        keys.push_back("key-" + n);
    }
    round_trip(argv[1], docs, queries, keys);
    samples.clear();
    for (int i = 0; i < 7; ++i)
        measure("full_round", [&] { round_trip(argv[1], docs, queries, keys); });
    std::cout << "workload,median_ms\n" << std::fixed << std::setprecision(3);
    for (auto &[name, times] : samples) {
        std::sort(times.begin(), times.end());
        std::cout << name << ',' << times[times.size()/2] << '\n';
    }
}
