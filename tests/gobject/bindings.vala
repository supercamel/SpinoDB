int main () {
    var db = new Spino.Database ();
    var rows = db.get_collection ("rows");
    var node = new Spino.DocNode ();
    node.set_object ();
    node.add_int_member ("i", int64.MIN);
    node.add_uint_member ("u", uint64.MAX);
    var view = node.get_view ();
    assert (view.get_int_member ("i") == int64.MIN);
    assert (view.get_uint_member ("u") == uint64.MAX);
    db.set_int_value ("i", int64.MIN);
    db.set_uint_value ("u", uint64.MAX);
    assert (db.get_int_value ("i") == int64.MIN);
    assert (db.get_uint_value ("u") == uint64.MAX);
    assert (rows.find_one_view ("{}") == null);
    try {
        rows.append_checked ("[]");
        assert_not_reached ();
    } catch (GLib.Error error) {
        assert (error is Spino.Error.DOCUMENT);
    }
    rows.append_node (node);
    var cursor = rows.find ("{}");
    assert (cursor != null && cursor.next_view () != null);
    assert (cursor.next_view () == null);
    stdout.printf ("Vala bindings passed\n");
    return 0;
}
