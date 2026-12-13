#include "test_support.h"

#include <algorithm>
#include <array>
#include <bitset>
#include <map>
#include <optional>

namespace
{
    using Spino::Collection;
    using Spino::Database;
    using std::string;
    using std::to_string;

    // Cartesian product of two fields. An absent field is distinct from zero.
    using Value = std::optional<int>;
    const std::array<Value, 4> values = {std::nullopt, -1, 0, 1};
    using Matches = std::bitset<values.size() * values.size()>;
    struct Predicate {
        string query;
        Matches expected;
    };

    std::vector<Predicate> predicates()
    {
        std::vector<Predicate> result = {{"{}", ~Matches{}}};
        for (string field : {"x", "y"}) {
            auto add = [&](const string &expression, auto accepts) {
                Matches expected;
                for (size_t id = 0; id < expected.size(); ++id) {
                    const auto index = field == "x" ? id / values.size() : id % values.size();
                    expected[id] = accepts(values[index]);
                }
                result.push_back({"{" + field + ":" + expression + "}", expected});
            };
            add("{$exists:true}", [](Value v) { return v.has_value(); });
            add("{$exists:false}", [](Value v) { return !v; });
            add("{$type:number}", [](Value v) { return v.has_value(); });
            for (int a : {-1, 0, 1}) {
                add(to_string(a), [a](Value v) { return v == a; });
                add("{$eq:" + to_string(a) + "}", [a](Value v) { return v == a; });
                add("{$ne:" + to_string(a) + "}", [a](Value v) { return v != a; });
                add("{$lt:" + to_string(a) + "}", [a](Value v) { return v && *v < a; });
                add("{$gt:" + to_string(a) + "}", [a](Value v) { return v && *v > a; });
                for (int b : {-1, 0, 1})
                    add("{$range:[" + to_string(a) + "," + to_string(b) + "]}",
                        [a,b](Value v) { return v && a <= *v && *v <= b; });
            }
            for (unsigned mask = 1; mask < 8; ++mask) {
                string list;
                for (int n : {-1, 0, 1}) {
                    if (mask & (1u << (n + 1))) {
                        if (!list.empty()) list += ",";
                        list += to_string(n);
                    }
                }
                auto contains = [mask](Value v) { return v && (mask & (1u << (*v + 1))); };
                add("{$in:[" + list + "]}", contains);
                add("{$nin:[" + list + "]}", [contains](Value v) { return !contains(v); });
            }
        }
        return result;
    }

    void check_queries()
    {
        const auto cases = predicates();
        size_t checks = 0;
        for (int indexes = 0; indexes < 4; ++indexes) {
            Spino::JournalWriter journal;
            Collection col("points", journal);
            if (indexes & 1) col.create_index("x");
            for (auto x : values) {
                for (auto y : values) {
                    string doc = "{";
                    if (x) doc += "\"x\":" + to_string(*x);
                    if (x && y) doc += ",";
                    if (y) doc += "\"y\":" + to_string(*y);
                    if (!col.append(doc + "}")) throw std::runtime_error("Cannot insert point");
                }
            }
            if (indexes & 2) col.create_index("y");

            auto check = [&](const string &query, Matches expected) {
                auto cursor = col.find(query);
                auto remaining = expected;
                bool correct = cursor->count() == expected.count();
                while (correct && cursor->has_next()) {
                    auto id = cursor->next_dom()->get_member("_id").get_uint();
                    correct = id < remaining.size() && remaining[id];
                    if (correct) remaining.reset(id);
                }
                if (!correct || remaining.any())
                    throw std::runtime_error("Unexpected matches for " + query +
                        " with index mask " + to_string(indexes) + ", expected IDs " + expected.to_string());
                ++checks;
            };

            for (const auto &a : cases) {
                check(a.query, a.expected);
                check("{$not:" + a.query + "}", ~a.expected);
                for (const auto &b : cases) {
                    const string operands = "[" + a.query + "," + b.query + "]}";
                    check("{$and:" + operands, a.expected & b.expected);
                    check("{$or:" + operands, a.expected | b.expected);
                }
            }
        }
        std::cout << checks << " query and index combinations passed\n";
    }
    // The reference store is ordered by generated ID. It has no query parser,
    // secondary indexes, or journal, and represents each row by its single value.
    using Rows = std::map<uint64_t, uint64_t>;

    void check_rows(Collection &col, const Rows &expected, const string &history)
    {
        if (col.size() != expected.size())
            throw std::runtime_error("Wrong collection size after " + history);
        for (string query : {"{}", "{v:0}", "{v:1}"}) {
            auto cursor = col.find(query);
            Rows actual;
            while (cursor->has_next()) {
                auto *doc = cursor->next_dom();
                auto id = doc->get_member("_id").get_uint();
                auto v = doc->get_member("v").get_uint();
                if (!actual.emplace(id, v).second)
                    throw std::runtime_error("Duplicate ID after " + history);
            }
            Rows wanted;
            for (auto [id, v] : expected)
                if (query == "{}" || query == "{v:" + to_string(v) + "}")
                    wanted.emplace(id, v);
            if (actual != wanted)
                throw std::runtime_error("Wrong rows for " + query + " after " + history);
        }
    }

    enum class Op { append0, append1, promote, upsert, dropOnes, dropFirst, clear, toggleIndex };
    constexpr std::array ops = {Op::append0, Op::append1, Op::promote, Op::upsert,
                                Op::dropOnes, Op::dropFirst, Op::clear, Op::toggleIndex};

    void check_history(size_t code, const test::TempDirectory &dir)
    {
        const auto log = dir.file("journal");
        const auto file = dir.file("snapshot");
        Database db;
        db.enable_journal(log);
        auto &col = *db.get_collection("rows");
        Rows rows;
        uint64_t next = 0;
        bool indexed = false;
        string history;
        for (int step = 0; step < 4; ++step) {
            const auto op = ops[code % ops.size()];
            code /= ops.size();
            size_t removed = 0;
            bool ok = true;
            switch (op) {
            case Op::append0:
            case Op::append1: {
                const int value = op == Op::append1 ? 1 : 0;
                history += " append" + to_string(value);
                ok = col.append("{\"v\":" + to_string(value) + "}");
                rows.emplace(next++, value);
                break;
            }
            case Op::promote:
                history += " promote";
                ok = col.update("{v:0}", R"({"v":1})");
                for (auto &row : rows) row.second = 1;
                break;
            case Op::upsert:
                history += " upsert";
                ok = col.upsert("{_id:0}", R"({"v":0})");
                rows.erase(0);
                rows.emplace(next++, 0);
                break;
            case Op::dropOnes:
                history += " dropOnes";
                for (auto it = rows.begin(); it != rows.end();) {
                    if (it->second == 1) {
                        it = rows.erase(it);
                        ++removed;
                    } else ++it;
                }
                ok = col.drop("{v:1}", SIZE_MAX) == removed;
                break;
            case Op::dropFirst:
                history += " dropFirst";
                ok = col.drop("{}", 1) == (rows.empty() ? 0u : 1u);
                if (!rows.empty()) rows.erase(rows.begin());
                break;
            case Op::clear:
                history += " clear";
                col.clear();
                rows.clear();
                break;
            case Op::toggleIndex:
                history += " toggleIndex";
                if (indexed) col.drop_index("v");
                else col.create_index("v");
                indexed = !indexed;
                break;
            }
            if (!ok) throw std::runtime_error("Unexpected operation result after " + history);
            check_rows(col, rows, history);
        }

        Database recovered;
        recovered.get_collection("rows");
        recovered.enable_journal(log);
        recovered.consolidate(file);
        check_rows(*recovered.get_collection("rows"), rows, "replay of" + history);
        if (!test::contents(log).empty() || recovered.load(file) != Spino::FILE_ERROR_NONE)
            throw std::runtime_error("Snapshot failed after" + history);
        check_rows(*recovered.get_collection("rows"), rows, "reload of" + history);
    }

    void check_histories()
    {
        constexpr size_t histories = ops.size() * ops.size() * ops.size() * ops.size();
        test::TempDirectory dir;
        for (size_t i = 0; i < histories; ++i) check_history(i, dir);
        std::cout << histories << " four-operation histories, replays and reloads passed\n";
    }

    void check_replay()
    {
        test::TempDirectory dir;
        const auto file = dir.file("snapshot");
        const auto log = dir.file("journal");
        size_t checks = 0;
        // Three base-three digits enumerate all ordered triples including ties.
        for (int code = 0; code < 27; ++code) {
            std::array<int, 3> order = {code / 9, code / 3 % 3, code % 3};
            for (bool indexed : {false, true}) {
                for (size_t limit = 0; limit <= order.size(); ++limit) {
                    Database live;
                    live.enable_journal(log);
                    auto *col = live.get_collection("rows");
                    for (auto v : order)
                        col->append("{\"v\":" + to_string(v) + "}");
                    if (live.save(file) != Spino::FILE_ERROR_NONE)
                        throw std::runtime_error("Cannot write replay fixture");
                    if (indexed) col->create_index("v");
                    const string context = "drop limit " + to_string(limit) +
                        (indexed ? " indexed" : " unindexed") + " in order " +
                        to_string(order[0]) + to_string(order[1]) + to_string(order[2]);
                    if (col->drop("{v:{$range:[0,2]}}", limit) != limit)
                        throw std::runtime_error("Wrong number deleted for " + context);
                    std::array<size_t, 3> ids = {0, 1, 2};
                    if (indexed)
                        std::stable_sort(ids.begin(), ids.end(),
                            [&](size_t a, size_t b) { return order[a] < order[b]; });
                    Rows survivors;
                    for (size_t rank = limit; rank < ids.size(); ++rank)
                        survivors.emplace(ids[rank], order[ids[rank]]);
                    check_rows(*col, survivors, context);

                    Database restored;
                    if (restored.load(file) != Spino::FILE_ERROR_NONE)
                        throw std::runtime_error("Cannot load replay fixture");
                    restored.enable_journal(log);
                    restored.consolidate(file);
                    check_rows(*restored.get_collection("rows"), survivors, "replay of " + context);
                    ++checks;
                }
            }
        }
        std::cout << checks << " ordered deletion and replay cases passed\n";
    }
}

void model_tests()
{
    check_histories();
    check_replay();
    check_queries();
}
