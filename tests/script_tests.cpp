#include "test_support.h"

using namespace Spino;

void script_tests()
{
    JournalWriter jw;
    Collection col("samples", jw);
    col.append(R"({"label":"test","on":true,"signed":-2,"count":7,"ratio":1.5,"nothing":null,"info":{"i":3},"a":["x",false,-1,2.5,3,null,[],{"i":4}]})");
    auto result = col.find("{}")->run_script(R"(
        total <- 0;
        function result(d) {
            total += d.signed + d.count + d.ratio + d.info.i + d.a[4] + d.a[7].i;
        }
        function finalize() { return [total]; }
    )");
    OwnedNode totals(DomNode::from_json(result));
    assert(totals->get_element(0).get_numeric_as_double() == 16.5);
    assert(col.find("{}")->run_script(R"(
        text <- "";
        function result(d) { text += d.label + d.a[0]; }
        function finalize() { return text; }
    )") == "testx");

    // An invalidated member is omitted from the script table.
    DomNode object;
    object.set_object();
    auto *member = dom_node_allocator.make();
    member->set_invalid();
    object.add_member("unused", member);
    HSQUIRRELVM vm = sq_open(32);
    squirrelPushJsonObj(vm, &object);
    assert(sq_getsize(vm, -1) == 0);
    sq_close(vm);

    test::CaptureOutput messages(std::cout);
    squirrelPrintFunc(nullptr, "count %d", 7);
    squirrelErrorFunc(nullptr, "message %s", "text");
    squirrelCompileError(nullptr, "compile", "test", 5, 2);
    assert(messages.str().find("count 7") != std::string::npos);
    assert(messages.str().find("message text") != std::string::npos);
    assert(messages.str().find("Line: 5 Col: 2") != std::string::npos);
}
