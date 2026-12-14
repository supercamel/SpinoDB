"""Exercise the installed typelib and check its ownership annotations."""
import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
from xml.etree import ElementTree

import gi

gi.require_version("Spino", "1.2")
from gi.repository import GLib, Spino


def expect_error(code, operation, *args):
    try:
        operation(*args)
    except GLib.Error as error:
        assert error.matches(Spino.error_quark(), code), error
    else:
        raise AssertionError(f"{operation} did not report an error")


def check_metadata(path):
    root = ElementTree.parse(path)
    assert root.find("{*}package").get("name") == "spino-1.2"
    for owner, method, transfer in [
        ("DocView", "get_string", "full"),
        ("DocView", "get_member", "full"),
        ("DocView", "get_element", "full"),
        ("DocView", "get_string_member", "full"),
        ("Collection", "find_one_view", "full"),
        ("Cursor", "next_view", "full"),
        ("Cursor", "next", "none"),
        ("Database", "execute", "full"),
    ]:
        result = root.find(
            f".//{{*}}class[@name='{owner}']/{{*}}method[@name='{method}']/{{*}}return-value"
        )
        assert result.get("transfer-ownership") == transfer, method
        assert result.get("nullable") == "1", method


def check_bindings(directory):
    db = Spino.Database.new()
    items = db.get_collection("items")
    assert items.find_one_view("{}") is None
    assert items.find("{}").next_view() is None
    expect_error(Spino.Error.DOCUMENT, items.append_checked, "[]")
    expect_error(Spino.Error.QUERY, items.update_checked, "{qty:}", "{}")
    expect_error(Spino.Error.QUERY, Spino.bind_query, "{text:?}", "[]")
    assert items.get_size() == 0

    doc = Spino.DocNode.new()
    doc.set_object()
    doc.add_int_member("low", -(2**63))
    doc.add_uint_member("high", 2**64 - 1)
    doc.add_string_member("text", "Sydney")
    doc.from_view(doc.get_view())
    items.append_node(doc)
    query = Spino.bind_query("{$and:[{text:?},{high:?}]}", json.dumps(["Sydney", 2**64 - 1]))
    assert items.find(query).count() == 1
    assert items.find(Spino.bind_query("{text:?}", json.dumps(['Sydney "A"\\?']))).count() == 0
    assert doc.get_view().get_value_type() == Spino.VALUETYPE.NULL
    patch = Spino.DocNode.new()
    patch.from_json('{"qty":5000000000}')
    items.update_node("{_id:10}", patch)
    items.update_node("{}", patch)
    assert patch.get_view().get_uint_member("qty") == 5_000_000_000

    cursor = items.find("{}")
    cursor.set_limit(sys.maxsize)
    row = cursor.next_view()
    assert row.get_int_member("low") == -(2**63)
    assert row.get_uint_member("high") == 2**64 - 1
    assert row.get_uint_member("qty") == 5_000_000_000
    assert row.get_string_member("text") == "Sydney"
    assert row.get_string_member("missing") is None
    assert cursor.next_view() is None and cursor.next() is None

    path = str(directory / "snapshot.db")
    journal = str(directory / "journal")
    expect_error(Spino.Error.LOAD, db.load_checked, path)
    expect_error(Spino.Error.SAVE, db.save_checked, str(directory))
    db.enable_journal(journal)
    assert db.save_checked(path)
    db.set_int_value("low", -(2**63))
    db.set_uint_value("high", 2**64 - 1)
    db.disable_journal()
    restored = Spino.Database.new()
    assert restored.load_checked(path)
    restored.enable_journal(journal)
    restored.consolidate(path)
    assert restored.get_int_value("low") == -(2**63)
    assert restored.get_uint_value("high") == 2**64 - 1
    assert json.loads(restored.get_collection("items").find_one("{}"))["high"] == 2**64 - 1


check_metadata(sys.argv[1])
with TemporaryDirectory() as temp:
    check_bindings(Path(temp))
print("PyGObject bindings passed")
