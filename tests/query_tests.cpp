#include "test_support.h"
#include <limits>

using namespace Spino;
using namespace test;

namespace
{
    // Compare the actual set of ids so a spurious match can't hide an omitted one.
    void matches(Collection &col, const std::string &query, std::vector<uint64_t> expected)
    {
        auto cursor = col.find(query);
        assert(cursor->count() == expected.size());
        std::vector<uint64_t> ids;
        while (cursor->has_next())
            ids.push_back(cursor->next_dom()->get_member("_id").get_uint());
        std::sort(ids.begin(), ids.end());
        assert(ids == expected);
        assert(!cursor->next() && !cursor->next_dom());
    }

    void test_predicates()
    {
        JournalWriter jw;
        Collection col("people", jw);
        col.append(R"({"name":"Ada","age":31,"active":true,"tags":["A"]})");
        col.append(R"({"name":"Amy","age":21,"active":false,"info":{}})");
        col.append(R"({"name":"Ben","age":41,"info":null})");
        col.append("{}");
        matches(col, " \t{ }\r\n", {0,1,2,3});
        matches(col, R"({name:{$ne:"Ada"}})", {1,2,3});
        matches(col, R"({name:{$startsWith:"A"}})", {0,1});
        matches(col, R"({name:{$regex:"^A.*"}})", {0,1});
        matches(col, R"({name:{$regex:"(?i)BEN"}})", {2});
        matches(col, R"({age:{$in:[21,31]}})", {0,1});
        matches(col, R"({name:{$nin:["Amy","Ben"]}})", {0,3});
        matches(col, "{info:{$exists:true}}", {1,2});
        matches(col, "{info:{$exists:false}}", {0,3});
        matches(col, "{name:{$type:string}}", {0,1,2});
        matches(col, "{age:{$type:number}}", {0,1,2});
        matches(col, "{active:{$type:bool}}", {0,1});
        matches(col, "{tags:{$type:array}}", {0});
        matches(col, "{info:{$type:object}}", {1});
        matches(col, "{info:{$type:null}}", {2});

        for (bool indexed : {false, true}) {
            if (indexed) {
                col.create_index("age");
                col.create_index("name");
                col.create_index("active");
            }
            matches(col, "{age:31}", {0});
            matches(col, "{active:true}", {0});
            matches(col, "{active:false}", {1});
            matches(col, R"({"name":{$eq:"Amy"}})", {1});
            matches(col, "{age:{$gt:31}}", {2});
            matches(col, "{age:{$lt:31}}", {1});
            matches(col, "{age:{$range:[21,31]}}", {0,1});
            matches(col, "{age:{$range:[41,21]}}", {});
            matches(col, "{$and:[{age:{$gt:21}},{active:true}]}", {0});
            matches(col, "{$and:[{age:{$lt:41}},{active:false}]}", {1});
            matches(col, "{$and:[{age:{$range:[21,41]}},{active:true}]}", {0});
            matches(col, R"({$or:[{name:"Ada"},{age:41}]})", {0,2});
            matches(col, R"({$not:{name:"Ben"}})", {0,1,3});
            matches(col, "{$and:[{$or:[{age:21},{age:31}]},{active:true}]}", {0});
            // A branch may skip the rest of its own group only. Its parent
            // must still evaluate the following siblings and any enclosing NOT.
            matches(col, "{$and:[{$or:[{age:31},{age:21},{age:41}]},{$not:{age:21}},{active:true}]}", {0});
            matches(col, "{$or:[{$and:[{age:21},{active:true},{}]},{age:41},{age:31}]}", {0,2});
            matches(col, "{$not:{$or:[{age:21},{age:31},{age:41}]}}", {3});
            matches(col, "{$and:[{$or:[{}]},{age:21}]}", {1});
        }
        col.drop_index("age");
        matches(col, "{age:31}", {0});
    }

    void test_large_numbers()
    {
        JournalWriter jw;
        Collection col("numbers", jw);
        for (auto literal : {"9007199254740992", "9007199254740993", "18446744073709551615",
                             "-9223372036854775808", "-9223372036854775807", "9007199254740992.0"})
            assert(col.append(std::string("{\"n\":") + literal + "}"));
        for (bool indexed : {false, true})
        {
            if (indexed)
                col.create_index("n");
            matches(col, "{n:9007199254740993}", {1});
            matches(col, "{n:9007199254740992.0}", {0,5});
            matches(col, "{n:{$gt:9007199254740992}}", {1,2});
            matches(col, "{n:{$lt:-9223372036854775807}}", {3});
            matches(col, "{n:{$range:[9007199254740993,18446744073709551614]}}", {1});
            matches(col, "{n:{$in:[-9223372036854775808,18446744073709551615]}}", {2,3});
            expect_error<parse_error>([&] { col.find("{n:18446744073709551616}"); });
            expect_error<parse_error>([&] { col.find("{n:-9223372036854775809}"); });
        }
        DomNode large(INT64_MAX), upper(UINT64_MAX), minimum(INT64_MIN);
        assert(large < DomNode(0x1p63) && large < DomNode(uint64_t{1} << 63));
        assert(upper < DomNode(0x1p64) && minimum == DomNode(-0x1p63));
        assert(DomNode(-0x1p63) < DomNode(INT64_MIN + 1));
    }

    void test_strings()
    {
        JournalWriter jw;
        Collection col("text", jw);
        col.append(R"({"text":"a\"b","a\"b":"ok"})");
        col.append(R"({"text":""})");
        matches(col, R"({"a\"b":"ok"})", {0});
        matches(col, R"({text:"a\"b"})", {0});
        matches(col, R"({text:""})", {1});
        col.create_index("a\"b");
        matches(col, R"({"a\"b":"ok"})", {0});
        col.create_index("text");
        matches(col, R"({text:"a\"b"})", {0});
        matches(col, R"({text:""})", {1});
    }

    std::string bound(const std::string &query, const std::string &json)
    {
        OwnedNode params(DomNode::from_json(json));
        return bind_query(query, *params);
    }

    void test_query_parameters()
    {
        JournalWriter jw;
        Collection col("items", jw);
        col.append(R"({"text":"Are \"we\" there? \\ 東京\n","n":18446744073709551615,"flag":true})");
        col.append(R"({"text":"a","n":-1.25})");
        col.append(R"({"text":"a\u0000b","n":-9223372036854775808})");
        col.append(R"({"text":"a\u0000c","n":0})");
        col.append(R"({"text":"?","n":1,"flag":false})");
        const auto text = bound("{text:?}", R"(["Are \"we\" there? \\ 東京\n"])");
        assert(text == R"({text:"Are \"we\" there? \\ 東京\n"})");
        assert(bound(R"({"a\"?":"?"})", "[]") == R"({"a\"?":"?"})");
        DomNode params;
        params.set_array();
        params.push_back(dom_node_allocator.make(std::string("a\0b", 3)));
        matches(col, bind_query("{text:?}", params), {2});
        params.push_back(dom_node_allocator.make(std::numeric_limits<double>::infinity()));
        expect_error<parse_error>([&] { bind_query("{text:{$in:[?,?]}}", params); });
        for (bool indexed : {false, true})
        {
            if (indexed)
            {
                col.create_index("text");
                col.create_index("n");
            }
            matches(col, text, {0});
            matches(col, bound(R"({$and:[{text:"?"},{flag:?}]})", "[false]"), {4});
            matches(col, bound("{$and:[{n:{$range:[?,?]}},{flag:{$exists:?}}]}", "[-1.25,1,false]"), {1,3});
            matches(col, bound("{text:{$startsWith:?}}", R"(["a\u0000"])"), {2,3});
            matches(col, bound("{text:{$gt:?}}", R"(["a\u0000b"])"), {3});
            matches(col, bound("{text:{$lt:?}}", R"(["a\u0000b"])"), {0,1,4});
            matches(col, bound("{text:{$in:[?,?]}}", R"(["a\u0000b","?"])"), {2,4});
            matches(col, R"({text:{$regex:"a"}})", {1});
            matches(col, bound("{n:{$eq:?}}", "[18446744073709551615]"), {0});
            matches(col, bound("{n:?}", "[-9223372036854775808]"), {2});
            matches(col, bound("{n:?}", R"(["1"])"), {});
        }

        for (const auto &params : {"{}", "[]", "[1,2]", "[null]", "[{}]", "[[1]]"})
            expect_error<parse_error>([&] { bound("{text:?}", params); });
        for (const auto &query : {"{?:1}", "{n:{?:1}}", "{n:{$type:?}}", "{text:{$regex:?}}",
                                  "{n:{$range:[?,2]}}", "{n:{$exists:?}}", "{n:?1}", R"({text:"?"})"})
            expect_error<parse_error>([&] { bound(query, R"(["abc"])"); });
        expect_error<parse_error>([&] { bound("{text:{$startsWith:?}}", "[true]"); });
        expect_error<parse_error>([&] { col.find("{text:?}"); });
        assert(col.update(text, R"({"changed":true})"));
        matches(col, "{changed:true}", {0});
        assert(col.drop(bound("{text:?}", R"(["a\u0000b"])"), SIZE_MAX) == 1);
        matches(col, "{}", {0,1,3,4});
    }

    void test_cursor_and_mutations()
    {
        JournalWriter jw;
        Collection col("people", jw);
        col.append(R"({"_id":5,"age":25,"info":{"a":1}})");
        col.append(R"({"_id":1,"age":20})");
        col.append(R"({"age":25,"info":{"b":2}})");
        matches(col, "{}", {1,5,6});
        auto cursor = col.find("{age:25}");
        cursor->set_limit(1);
        assert(cursor->count() == 1);
        assert(cursor->next_dom()->get_member("_id").get_uint() == 5);
        assert(!cursor->has_next());
        assert(col.find_one("{age:25}").find("\"_id\":5") != std::string::npos);
        assert(col.find_one("{age:19}").empty());

        col.create_index("age");
        DomNode age(25);
        assert(col.find_one_dom("age", age));
        assert(!col.find_one_dom("noindex", age));
        assert(col.update("{age:25}", R"({"age":26,"info":{"c":3}})"));
        assert(!col.find_one_dom("age", age));
        matches(col, "{age:26}", {5,6});
        auto info = col.find_one_dom("{_id:5}")->get_member("info");
        assert(info.has_member("a") && info.has_member("c"));
        assert(col.update("{_id:6}", R"({"age":30})"));
        col.drop_index("age");
        assert(col.update("{age:30}", R"({"name":"Ada"})"));
        assert(col.upsert("{age:20}", R"({"age":27})"));
        assert(col.size() == 3);
        assert(col.drop("{age:27}", 2) == 1);
        assert(col.drop("{}", 1) == 1);
        col.clear();
        assert(col.size() == 0);
        matches(col, "{}", {});
    }
    void test_query_contracts()
    {
        JournalWriter jw;
        Collection col("text", jw);
        col.append(R"({"text":"\b\f\n\r\t\u0041"})");
        matches(col, R"({text:"\b\f\n\r\t\u0041"})", {0});
        matches(col, "{$and:[{},{}]}", {0});
        for (const std::string query : {
                 ".", "?", "@", "{text:-}", "{text:1e999}", "{text:-inf}", "{text:0x10}",
                 R"({text:"open)", R"({text:"\q"})",
                 "{text:\"a\nb\"}", R"({"te\u0000xt":"abc"})",
                 "{$and:[{} }", "{true:1}", "{text:{$type:unknown}}",
                 "{text:{field:1}}", "{text:}", "{text:{$in:[1 2]}}",
                 R"({text:{$regex:"["}})", "{} {}"}) {
            expect_error<parse_error>([&] { col.find(query); });
        }
        matches(col, "{}", {0});
        col.clear();
        expect_error<parse_error>([&] { col.upsert("{text:?}", "{}"); });
        assert(col.size() == 0);
    }

    void test_executor()
    {
        assert(*parse_error().what());
        QueryExecutor executor;
        DomNode document;
        document.set_object();
        assert(executor.execute_query(&document));
        std::vector<Token> tokens = {Token(TOK_BOOL_LITERAL, "false", 5), Token(TOK_EOF)};
        executor.set_instructions(&tokens);
        assert(!executor.execute_query(&document));

        Token count(TOK_NUMERIC_LITERAL);
        count.value = 2;
        tokens = {Token(TOK_BOOL_LITERAL, "true", 4), Token(TOK_BOOL_LITERAL, "false", 5),
                  count, Token(TOK_AND)};
        executor.set_instructions(&tokens);
        assert(!executor.execute_query(&document));
        tokens.back() = Token(TOK_OR);
        executor.set_instructions(&tokens);
        assert(executor.execute_query(&document));

        for (int t = TOK_LH_BRACE; t <= TOK_EOF; ++t)
            assert(*token_to_string(static_cast<TOKEN>(t)));
    }

    void test_cursor_resume()
    {
        JournalWriter jw;
        Collection col("rows", jw);
        for (int i = 0; i < 5; ++i)
            col.append(i % 2 ? R"({"label":"skip"})" : R"({"label":"a longer matching label"})");

        auto all = col.find("{}");
        all->set_limit(1);
        assert(all->count() == 1);
        assert(all->next_dom()->get_member("_id").get_uint() == 0);
        assert(all->count() == 1 && !all->has_next());
        all->set_limit(0);
        assert(all->count() == 0);
        all->set_limit(10);
        assert(all->count() == 5);
        assert(all->next_dom()->get_member("_id").get_uint() == 1);

        // The query text and parser are gone by the time the cursor resumes.
        auto cursor = col.find(std::string(R"({label:"a longer matching label"})"));
        cursor->set_limit(1);
        assert(cursor->next_dom()->get_member("_id").get_uint() == 0);
        assert(cursor->count() == 1 && !cursor->has_next());
        cursor->set_limit(0);
        assert(cursor->count() == 0);
        cursor->set_limit(3);
        assert(cursor->count() == 3);
        assert(cursor->next_dom()->get_member("_id").get_uint() == 2);
        assert(cursor->count() == 3);
        assert(cursor->next_dom()->get_member("_id").get_uint() == 4);
        assert(!cursor->next() && cursor->count() == 3);
    }

    void test_bulk_index_changes()
    {
        JournalWriter jw;
        Collection col("rows", jw);
        col.create_index("group");
        col.create_index("label");
        for (int i = 0; i < 6; ++i)
            col.append(i % 2 ? R"({"group":1,"label":"duplicate long label"})"
                             : R"({"group":0,"label":"duplicate long label"})");
        assert(col.update("{group:1}", R"({"label":"replacement long label","flag":true})"));
        matches(col, R"({label:"duplicate long label"})", {0,2,4});
        matches(col, R"({label:"replacement long label"})", {1,3,5});
        assert(col.drop("{$and:[{group:1},{flag:true}]}", 2) == 2);
        matches(col, "{group:1}", {5});
        matches(col, R"({label:"replacement long label"})", {5});
    }
}

void query_tests()
{
    test_query_contracts();
    test_executor();
    test_cursor_resume();
    test_bulk_index_changes();
    test_predicates();
    test_large_numbers();
    test_strings();
    test_query_parameters();
    test_cursor_and_mutations();
}
