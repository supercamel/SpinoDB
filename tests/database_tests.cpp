#include "test_support.h"

using namespace Spino;
using namespace test;

namespace
{
    const char *ok = R"({"msg":"OK"})";

    // Unlike save(), exporting JSON leaves the pending journal intact.
    std::string snapshot(const Database &db, const TempDirectory &dir)
    {
        const auto path = dir.file("snapshot.json");
        db.save_json(path);
        auto data = contents(path);
        assert(!data.empty());
        return data;
    }

    void expect_rejection(Database &db, const TempDirectory &dir, const std::string &command)
    {
        const auto before = snapshot(db, dir);
        const auto journal = contents(dir.file("journal"));
        const auto response = db.execute(command);
        rapidjson::Document result;
        result.Parse(response.data(), response.size());
        assert(!result.HasParseError() && result.IsObject() && result.HasMember("error"));
        assert(result["error"].IsString() && result["error"].GetStringLength() > 0);
        assert(!result.HasMember("msg"));
        assert(snapshot(db, dir) == before);
        assert(contents(dir.file("journal")) == journal);
    }

    void test_store_and_files()
    {
        TempDirectory dir;
        Database db;
        auto *people = db.get_collection("people");
        auto *cities = db.get_collection("cities");
        assert(db.has_collection("cities"));
        assert(db.get_collection("cities") == cities);
        assert(db.listCollections() == std::vector<std::string>({"people", "cities"}));
        db.drop_collection("absent");
        people->append(R"({"name":"Ada","address":{"city":"Sydney"}})");
        people->append(R"({"name":"Ben"})");
        cities->append(R"({"name":"Sydney"})");

        db.set_string_value("a\"b", "quoted key");
        assert(std::string(db.get_string_value("a\"b")) == "quoted key");
        assert(!db.has_key("a") && !db.get_bool_value("a"));
        assert(db.get_int_value("a") == 0 && db.get_uint_value("a") == 0);
        assert(db.get_double_value("a") == 0 && std::string(db.get_string_value("a")).empty());
        db.set_bool_value("enabled", true);
        db.set_string_value("name", "Ada");
        {
            CaptureOutput output(std::cout);
            db.print_keystore();
            assert(output.str().find(R"("v":"Ada")") != std::string::npos);
        }
        db.set_int_value("n", 5);
        db.set_int_value("n", -10);
        db.set_uint_value("u", 10);
        db.set_int_value("min", INT64_MIN);
        db.set_int_value("max", INT64_MAX);
        db.set_uint_value("umax", UINT64_MAX);
        db.set_double_value("score", 1.5);
        assert(db.get_uint_value("max") == INT64_MAX && db.get_int_value("u") == 10);
        assert(db.get_uint_value("min") == 0 && db.get_int_value("umax") == 0);
        assert(!db.get_bool_value("name") && db.get_double_value("enabled") == 0);
        assert(std::string(db.get_string_value("score")).empty());
        const auto revision = cities->revision();
        const auto version = *revision.lock();
        cities->create_index("name");
        assert(*revision.lock() != version);
        assert(db.has_key("enabled"));
        const auto file = dir.file("data.db");
        assert(db.load(file) != FILE_ERROR_NONE);
        assert(db.save(file) == FILE_ERROR_NONE);
        const auto saved = contents(file);
        auto interrupted = dir.file("interrupted");
        auto reject = [&](const std::string &bytes) {
            std::ofstream(interrupted, std::ios::binary).write(bytes.data(), bytes.size());
            assert(db.load(interrupted) == FILE_ERROR_PARSE_ERROR);
            assert(db.get_collection("people") == people && people->size() == 2);
            assert(!revision.expired() && db.get_int_value("min") == INT64_MIN);
        };
        reject("");
        reject(saved.substr(0, 4));
        reject(saved.substr(0, saved.find("Sydney") + 2));
        reject(saved.substr(0, saved.size() - 2));
        reject(saved.substr(0, saved.size() - 1));
        auto duplicate = saved;
        duplicate.replace(duplicate.find("cities"), 6, "people");
        reject(duplicate);
        db.save_not_bson_collection("people", dir.file("people.db"));
        db.save_not_bson_keystore(dir.file("keys.db"));
        db.save_json(dir.file("data.json"));
        OwnedNode json(DomNode::from_json_file(dir.file("data.json")));
        assert(json->get_member("people").get_element(1).get_member("name").stringify() == R"("Ben")");
        assert(json->has_member("cities"));
        people->clear();
        assert(db.load(file) == FILE_ERROR_NONE);
        assert(revision.expired());
        assert(db.get_collection("people")->size() == 2);
        assert(db.get_bool_value("enabled") && db.get_int_value("n") == -10);
        assert(db.get_uint_value("u") == 10 && db.get_double_value("score") == 1.5);
        assert(db.get_int_value("min") == INT64_MIN);
        assert(db.get_int_value("max") == INT64_MAX);
        assert(db.get_uint_value("umax") == UINT64_MAX);
        assert(std::string(db.get_string_value("name")) == "Ada");

        Database restored;
        restored.load_not_bson_collection("other", dir.file("people.db"));
        restored.load_not_bson_collection("__SpinoKeyValueStore__", dir.file("keys.db"));
        assert(restored.get_collection("other")->size() == 2);
        assert(restored.get_int_value("n") == -10);
    }

    void test_commands()
    {
        Database db;
        assert(db.execute(R"({"cmd":"createIndex","collection":"c","field":"v"})") == ok);
        for (int i : {1,2,3}) {
            auto cmd = R"({"cmd":"append","collection":"c","document":"{\"v\":)" + std::to_string(i) + R"(}"})";
            assert(db.execute(cmd) == ok);
        }
        assert(db.execute(R"({"cmd":"count"})") == R"({"r":1,"count":1})");
        assert(db.execute(R"({"cmd":"count","collection":"c"})") == R"({"r":1,"count":3})");
        assert(db.execute(R"({"cmd":"findOne","collection":"c","query":"{v:2}"})") == R"({"_id":1,"v":2})");
        assert(db.execute(R"({"cmd":"find","collection":"c","query":"{}","limit":2})") ==
               R"([{"_id":0,"v":1},{"_id":1,"v":2}])");
        assert(db.execute(R"({"cmd":"update","collection":"c","query":"{v:2}","document":"{\"v\":4}"})") == ok);
        auto *col = db.get_collection("c");
        assert(col->find_one("{v:2}").empty());
        assert(col->find_one("{v:4}") == R"({"_id":1,"v":4})");
        assert(db.execute(R"({"cmd":"upsert","collection":"c","query":"{v:3}","document":"{\"v\":5}"})") == ok);
        assert(col->find_one("{v:3}").empty());
        assert(col->find("{v:5}")->count() == 1);
        assert(db.execute(R"({"cmd":"dropIndex","collection":"c","field":"v"})") == ok);
        assert(db.execute(R"({"cmd":"drop","collection":"c","query":"{}","limit":1})") == ok);
        assert(db.get_collection("c")->size() == 2);
        assert(db.execute(R"({"cmd":"drop","collection":"c","query":"{}","limit":0})") == ok);
        assert(db.get_collection("c")->size() == 0);
        assert(db.execute(R"({"cmd":"dropCollection","collection":"c"})") == ok);
        assert(!db.has_collection("c"));
        assert(db.execute(R"({"cmd":"setValue","key":"mode","value":"day"})") == ok);
        assert(db.execute(R"({"cmd":"setValue","key":"mode","value":"night"})") == ok);
        OwnedNode result(DomNode::from_json(db.execute(R"({"cmd":"getValue","key":"mode"})")));
        assert(result->get_member("v").stringify() == R"("night")");
    }

    void test_command_contracts()
    {
        TempDirectory dir;
        Database db;
        db.enable_journal(dir.file("journal"));
        db.set_string_value("mode", "day");
        for (const auto &cmd : {"createIndex", "dropIndex", "dropCollection", "findOne", "find",
                                "append", "update", "upsert", "drop", "getValue", "setValue", "unknown"}) {
            const auto command = std::string(R"({"cmd":")") + cmd + R"("})";
            expect_rejection(db, dir, command);
        }
        for (auto command : {
            R"({"cmd":"count","collection":1})", R"({})", R"({"cmd":0})", R"({"cmd":"getValue","key":1})",
            R"({"cmd":"createIndex","collection":"c","field":1})",
            R"({"cmd":"dropIndex","collection":"c","field":1})",
            R"({"cmd":"find","collection":"c","query":0})",
            R"({"cmd":"findOne","collection":"c","query":0})",
            R"({"cmd":"append","collection":"c","document":0})",
            R"({"cmd":"update","collection":"c","query":"{}","document":0})",
            R"({"cmd":"upsert","collection":"c","query":"{}","document":0})",
            R"({"cmd":"drop","collection":"c","query":"{}","limit":"one"})",
            R"({"cmd":"drop","collection":"c","query":"{}","limit":-1})",
            R"({"cmd":"drop","collection":"c","query":"{}","limit":false})",
            R"({"cmd":"drop","collection":"c","query":"{}","limit":0.25})",
            R"({"cmd":"findOne","collection":"c\u0000d","query":"{}"})",
            R"({"cmd":"upsert","collection":"c","query":"{n:?}","params":[],"document":"{}"})",
            R"({"cmd":"dropCollection","collection":"c","query":"{}","params":[]})"
        }) {
            expect_rejection(db, dir, command);
        }
        assert(db.listCollections().empty());
        auto *col = db.get_collection("c");
        col->create_index("v");
        col->append(R"({"v":1})");
        const auto pending = contents(dir.file("journal"));
        DomNode value(1);
        for (auto command : {
            R"({"cmd":"append","collection":"c","document":"[]"})",
            R"({"cmd":"update","collection":"c","query":"{}","document":"[]"})",
            R"({"cmd":"upsert","collection":"c","query":"{}","document":"[]"})",
            R"({"cmd":"drop","collection":"c","query":"{v:?}","params":[{}],"limit":1})",
            R"({"cmd":"drop","collection":"c","query":"{v:1}\u0000","limit":1})",
            R"({"cmd":"update","collection":"c","query":"{v:?}","params":[1,2],"document":"{}"})",
            R"({"cmd":"append","collection":"c","document":"{}\u0000"})",
            R"({"cmd":"setValue","key":"mode\u0000","value":"day"})"
        }) {
            expect_rejection(db, dir, command);
            auto *found = col->find_one_dom("v", value);
            assert(found && found->stringify() == R"({"_id":0,"v":1})");
        }
        DomNode scalar(1);
        col->append(&scalar);
        col->upsert("{}", &scalar);
        col->update("{}", &scalar);
        col->drop_index("_id");
        assert(!col->append(R"({"_id":"one"})"));
        OwnedNode wrong_id(DomNode::from_json(R"({"_id":"one"})"));
        col->append(wrong_id.get());
        assert(col->size() == 1 && col->find_one("{}") == R"({"_id":0,"v":1})");
        assert(contents(dir.file("journal")) == pending);

        // A rejected operation must leave the next normal write usable.
        assert(col->append(R"({"v":2})"));
        assert(col->find_one("{v:2}") == R"({"_id":1,"v":2})");
        const auto after = contents(dir.file("journal"));
        assert(after.size() > pending.size() && after.compare(0, pending.size(), pending) == 0);
    }

    void test_bound_commands()
    {
        TempDirectory dir;
        Database db;
        const auto log = dir.file("journal");
        db.enable_journal(log);
        auto *col = db.get_collection("c");
        col->append(R"({"name":"A"})");
        col->append(R"({"name":"A\u0000B"})");
        col->create_index("name");
        assert(db.execute(R"({"cmd":"findOne","collection":"c","query":"{name:?}","params":["A\u0000B"]})") ==
               R"({"_id":1,"name":"A\u0000B"})");
        assert(db.execute(R"({"cmd":"update","collection":"c","query":"{name:?}","params":["A\u0000B"],"document":"{\"ok\":true}"})") == ok);
        assert(db.execute(R"({"cmd":"find","collection":"c","query":"{ok:?}","params":[true]})") ==
               R"([{"_id":1,"name":"A\u0000B","ok":true}])");
        assert(db.execute(R"({"cmd":"upsert","collection":"c","query":"{name:?}","params":["A"],"document":"{\"name\":\"C\"}"})") == ok);
        assert(db.execute(R"({"cmd":"drop","collection":"c","query":"{name:?}","params":["C"],"limit":1})") == ok);
        assert(col->size() == 1 && col->find_one("{ok:true}") == R"({"_id":1,"name":"A\u0000B","ok":true})");
        db.disable_journal();
        Database restored;
        restored.enable_journal(log);
        assert(restored.consolidate(dir.file("snapshot")) == FILE_ERROR_NONE);
        assert(snapshot(restored, dir) == snapshot(db, dir));

        const std::string name = "north \"A\"\\B\n";
        db.get_collection(name)->append("{}");
        OwnedNode exported(DomNode::from_json(snapshot(db, dir)));
        assert(exported->has_member(name));
    }

    void test_recovery()
    {
        TempDirectory dir;
        const auto file = dir.file("snapshot");
        const auto journal = dir.file("journal");
        Database db;
        db.enable_journal(journal);
        auto *col = db.get_collection("c");
        col->append(R"({"v":1})");
        db.set_string_value("k", "first");
        assert(db.save(file) == FILE_ERROR_NONE);
        assert(contents(journal).empty());
        col->append(R"({"v":2})");
        col->update("{v:1}", R"({"v":3})");
        assert(col->drop("{}", 0) == 0);
        db.set_string_value("k", "second");
        db.get_collection("other")->append("{}");
        db.get_collection("other")->clear();
        db.disable_journal();
        const auto expected = snapshot(db, dir);
        const auto changes = contents(journal);
        assert(!changes.empty());

        Database restored;
        restored.enable_journal(journal);
        assert(restored.load(file) == FILE_ERROR_NONE);
        assert(contents(journal) == changes);
        assert(restored.consolidate(file) == FILE_ERROR_NONE);
        assert(contents(journal).empty());
        assert(snapshot(restored, dir) == expected);
        assert(restored.load(file) == FILE_ERROR_NONE);
        assert(snapshot(restored, dir) == expected);
        assert(contents(journal).empty());
        assert(restored.get_collection("c")->size() == 2);
        assert(!restored.get_collection("c")->find_one("{v:3}").empty());
        assert(restored.get_collection("other")->size() == 0);
        assert(std::string(restored.get_string_value("k")) == "second");
    }

    void test_drop_journal_contract()
    {
        TempDirectory dir;
        const auto log = dir.file("journal");
        const auto file = dir.file("snapshot");
        Database db;
        auto *col = db.get_collection("rows");
        col->append(R"({"v":0})");
        col->append(R"({"v":1})");
        db.enable_journal(log);
        const auto before = snapshot(db, dir);
        const string drop = R"({"cmd":"drop","collection":"rows","query":"{}","limit":2)";

        // A mismatch must leave even the first requested row untouched.
        for (const auto ids : {"[0,2]", "[0]", R"([0,"one"])"}) {
            const auto entry = drop + R"(,"ids":)" + ids + "}\n";
            std::ofstream(log) << entry;
            CaptureOutput errors(std::cerr);
            db.consolidate(file);
            assert(errors.str().find("Journal deletion") != string::npos);
            assert(snapshot(db, dir) == before);
            assert(contents(log) == entry && !std::filesystem::exists(file));
        }

        // Older versions stored only the query and deletion count.
        std::ofstream(log) << drop << "}\n";
        db.consolidate(file);
        assert(col->size() == 0 && contents(log).empty());
    }

    void test_failed_save()
    {
        TempDirectory dir;
        Database db;
        const auto file = dir.file("missing/file");
        const auto journal = dir.file("journal");
        db.enable_journal(journal);
        db.get_collection("c")->append("{}");
        auto pending = contents(journal);
        assert(!pending.empty());
        const auto expected = snapshot(db, dir);
        assert(db.save(file) == FILE_ERROR_WRITE_ERROR);
        assert(snapshot(db, dir) == expected);
        assert(contents(journal) == pending);
        if (std::filesystem::exists("/dev/full"))
            assert(db.save("/dev/full") == FILE_ERROR_WRITE_ERROR);
        assert(contents(journal) == pending);
        assert(snapshot(db, dir) == expected);

        const auto retry = dir.file("retry.db");
        assert(db.save(retry) == FILE_ERROR_NONE);
        assert(contents(journal).empty());
        Database reopened;
        assert(reopened.load(retry) == FILE_ERROR_NONE);
        assert(snapshot(reopened, dir) == expected);

        std::ofstream(journal) << R"({"cmd":"unknown"})" << std::endl;
        const auto failed_record = contents(journal);
        CaptureOutput errors(std::cerr);
        assert(db.consolidate(dir.file("unsaved")) == FILE_ERROR_PARSE_ERROR);
        assert(errors.str().find("Journal replay failed") != std::string::npos);
        assert(!std::filesystem::exists(dir.file("unsaved")));
        assert(contents(journal) == failed_record);
        db.get_collection("c")->append("{}");
        assert(contents(journal).size() > failed_record.size());

        JournalWriter writer;
        writer.set_path(file);
        writer.set_enabled(true);
        CaptureOutput output(std::cout);
        writer.append("test");
        assert(output.str().find("Error writing to journal") != std::string::npos);
        assert(!std::filesystem::exists(file));
    }

    void test_key_index_and_catalog()
    {
        TempDirectory dir;
        Database db;
        const std::string key = "long key with a \"quote\"";
        db.set_string_value(key, "first");
        auto *store = db.get_collection("__SpinoKeyValueStore__");
        store->drop_index("k");
        assert(db.has_key(key));
        db.set_string_value(key, "second");
        assert(std::string(db.get_string_value(key)) == "second");
        store->create_index("k");
        db.set_string_value(key, "third");
        assert(store->size() == 1 && std::string(db.get_string_value(key)) == "third");

        for (int i = 0; i < 150; ++i)
            db.get_collection("collection" + std::to_string(i));
        db.enable_journal(dir.file("catalog.log"));
        db.drop_collection(db.get_collection("collection3")->get_name());
        assert(contents(dir.file("catalog.log")) == "{\"cmd\":\"dropCollection\",\"collection\":\"collection3\"}\n");
        db.disable_journal();
        assert(!db.has_collection("collection3"));
        db.get_collection("collection3");
        const auto names = db.listCollections();
        assert(names.size() == 150 && names.back() == "collection3");
        assert(db.save(dir.file("data")) == FILE_ERROR_NONE);
        db.get_collection("extra");
        assert(db.load(dir.file("data")) == FILE_ERROR_NONE);
        assert(!db.has_collection("extra") && db.listCollections() == names);
        assert(db.get_collection("collection3")->size() == 0);
    }

    void test_journal_switch()
    {
        TempDirectory dir;
        JournalWriter writer;
        writer.set_path(dir.file("first"));
        writer.append("ignored");
        assert(!std::filesystem::exists(dir.file("first")));
        writer.set_enabled(true);
        writer.append("one");
        assert(contents(dir.file("first")) == "one\n");
        writer.set_path(dir.file("second"));
        writer.append("two");
        writer.set_enabled(false);
        writer.set_enabled(true);
        writer.append("three");
        assert(contents(dir.file("first")) == "one\n");
        assert(contents(dir.file("second")) == "two\nthree\n");
    }

    void test_snapshot_batches()
    {
        TempDirectory dir;
        Database db;
        auto *rows = db.get_collection("rows");
        const std::string payload(70000, 'x');
        rows->append(R"({"n":1})");
        rows->append("{\"text\":\"" + payload + "\"}");
        rows->append(R"({"n":2})");
        std::ostringstream expected(std::ios::binary | std::ios::out);
        auto cursor = rows->find("{}");
        while (cursor->has_next()) {
            expected.put(DOM_NODE_TYPE_OBJECT);
            cursor->next_dom()->to_not_bson(expected);
        }
        std::ostringstream actual(std::ios::binary | std::ios::out);
        rows->to_not_bson(actual);
        assert(actual.str() == expected.str());
        assert(db.save(dir.file("batch")) == FILE_ERROR_NONE);
        assert(db.load(dir.file("batch")) == FILE_ERROR_NONE);
        rows = db.get_collection("rows");
        assert(rows->size() == 3);
        assert(rows->find_one_dom("{_id:1}")->get_member("text").get_string_length() == payload.size());
        assert(rows->find_one_dom("{_id:2}")->get_member("n").get_uint() == 2);
    }
}

void database_tests()
{
    test_store_and_files();
    test_commands();
    test_bound_commands();
    test_command_contracts();
    test_recovery();
    test_drop_journal_contract();
    test_failed_save();
    test_key_index_and_catalog();
    test_journal_switch();
    test_snapshot_batches();
}
