#include "test_support.h"

using namespace test;
using namespace Spino;

namespace
{
    void test_values()
    {
        DomNode a(int64_t(-20)), b(-20), c(uint64_t(42)), d(uint32_t(42)), flag(true);
        assert(a == b && c.equals(&d) && a < c && flag.get_bool());
        assert(!a.get_string() && !a.get_string_length());
        DomNode first(std::string("alpha")), last("omega", 5, true);
        assert(first < last && last > first && first <= last && last >= first);
        assert(!(first <= a) && first.get_numeric_as_double() == 0);
        DomView view;
        view = first;
        assert(view == first);

        DomNode text(strdup("long string owned by node"), 0, false);
        DomNode moved;
        moved = text;
        moved = moved;
        assert(moved.stringify() == R"("long string owned by node")");
        assert(text.get_type() == DOM_NODE_TYPE_INVALID && text.stringify().empty());
        DomNode copy;
        copy.copy(&text);
        assert(copy.get_type() == DOM_NODE_TYPE_INVALID);
        moved.set_null();
        assert(moved.stringify() == "null");
        for (int i = DOM_NODE_TYPE_INVALID; i < DOM_NODE_TYPE_END; ++i)
            assert(*dom_node_type_to_string(static_cast<DOM_NODE_TYPE>(i)));
        assert(std::string(dom_node_type_to_string(DOM_NODE_TYPE_END)).empty());

        const std::string special = "plain\ttext\n\\\"";
        assert(unescape(escape(special)) == special);
        expect_error<std::runtime_error>([] { unescape(R"(\q)"); });
    }

    void test_arrays_and_objects()
    {
        OwnedNode parent(DomNode::from_json(R"({"a":[1,2,3],"b":true})"));
        const auto allocated = dom_node_allocator.get_n_allocations();
        parent->add_member("b", dom_node_allocator.make(false));
        assert(parent->get_member("b").get_bool());
        assert(dom_node_allocator.get_n_allocations() == allocated);

        auto members = parent->member_begin();
        assert(members.has_next() && std::string(members.get_key()) == "a");
        assert((*members).get_type() == DOM_NODE_TYPE_ARRAY);
        ++members;
        assert(members->get_bool());
        members++;
        assert(members == parent->member_end() && !members.has_next());

        auto *a = parent->get_member_node("a");
        assert(a->get_element(0).get_uint() == 1);
        a->get_element_node(1)->set_int(-2);
        auto iter = a->element_begin();
        assert(iter && iter.get_value().get_uint() == 1);
        assert(iter.next().get_uint() == 1);
        iter = a->erase(iter);
        assert(iter.has_next() && iter->get_uint() == 3);
        ++iter;
        assert(iter == a->element_end());
        a->pop_back();
        assert(a->stringify() == "[1]");
        a->pop_back();
        a->pop_back();
        assert(!a->element_begin());
        expect_error<std::out_of_range>([&] { a->get_element(0); });
        parent->remove_member("b");
        assert(parent->stringify() == R"({"a":[]})");
    }

    void test_scalar_operations()
    {
        DomNode scalar(2);
        expect_error<std::runtime_error>([&]{ scalar.get_member("a"); });
        expect_error<std::runtime_error>([&]{ scalar.get_element(0); });
        expect_error<std::runtime_error>([&]{ scalar.element_begin(); });
        expect_error<std::runtime_error>([&]{ scalar.element_end(); });
        expect_error<std::runtime_error>([&]{ scalar.member_begin(); });
        expect_error<std::runtime_error>([&]{ scalar.member_end(); });

        DomNode arr;
        arr.set_array();
        DomNode child(3);
        CaptureOutput errors(std::cout);
        scalar.add_member("a", &child);
        scalar.remove_member("a");
        scalar.push_back(&child);
        scalar.pop_back();
        assert(!scalar.get_member_node("a") && !scalar.get_element_node(0));
        assert(scalar.erase(arr.element_begin()) == arr.element_end());
        assert(scalar.get_int() == 2);
        assert(errors.str().find("not an object") != std::string::npos);
        assert(errors.str().find("not an array") != std::string::npos);
    }

    void test_round_trip()
    {
        TempDirectory dir;
        const auto path = dir.file("values.json");
        const std::string json = R"({"values":[null,true,false,1,-1,1.25,-5000000000,5000000000,"short","a longer string value",[[]],{"nested":1}]})";
        std::ofstream(path) << json;
        OwnedNode original(DomNode::from_json_file(path));
        DomNode copy;
        copy.copy(original.get());
        original.reset();
        assert(copy.stringify() == json);

        std::vector<char> buffer;
        copy.to_not_bson_buff(buffer);
        std::ostringstream stream;
        copy.to_not_bson(stream);
        assert(std::string(buffer.begin(), buffer.end()) == stream.str());
        const auto binary = dir.file("values.bin");
        std::ofstream(binary, std::ios::binary) << stream.str();
        std::ifstream file(binary, std::ios::binary);
        DomNode restored;
        restored.set_object();
        restored.from_not_bson(file, DOM_NODE_TYPE_OBJECT);
        assert(restored.stringify() == json);
        assert(file.peek() == EOF);
        file.clear();
        restored.from_not_bson(file, DOM_NODE_TYPE_INVALID);
        assert(file.fail());
    }

    void test_parser_reuse()
    {
        assert(*json_parse_error().what());
        Parser parser;
        const auto before = dom_node_allocator.get_n_allocations();
        expect_error<json_parse_error>([&]{ parser.parse(R"({"name":)"); });
        expect_error<json_parse_error>([&]{ parser.parse(std::string("{}\0", 3)); });
        expect_error<json_parse_error>([&]{ parser.parse(R"({"a\u0000b":1})"); });
        assert(dom_node_allocator.get_n_allocations() == before);
        // The SAX handler must reject a non-string key and release its nodes.
        {
            Parser handler;
            handler.StartObject();
            handler.Int(1);
            handler.Bool(true);
            assert(!handler.EndObject(1));
        }
        assert(dom_node_allocator.get_n_allocations() == before);
        OwnedNode parsed(parser.parse(R"({"name":"Ada"})"));
        assert(parsed->get_member("name").stringify() == R"("Ada")");
    }

    void test_pool_recovery()
    {
        struct Item {
            explicit Item(bool fail) { if (fail) throw std::runtime_error("construction failed"); }
        };
        ObjectAllocator<Item, 1> pool;
        expect_error<std::runtime_error>([&]{ pool.make(true); });
        assert(pool.get_n_allocations() == 0);
        auto *first = pool.make(false);
        auto *second = pool.make(false);
        assert(first != second && pool.get_n_allocations() == 2);
        pool.delete_object(first);
        pool.delete_object(second);
        assert(pool.get_n_allocations() == 0);
    }
}

void dom_tests()
{
    test_values();
    test_arrays_and_objects();
    test_scalar_operations();
    test_round_trip();
    test_parser_reuse();
    test_pool_recovery();
}
