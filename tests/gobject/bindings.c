#include <Spino-1.2.h>
#include <glib/gstdio.h>

static void test_values(void)
{
    g_assert_true(G_TYPE_IS_ENUM(SPINO_VALUETYPE));
    g_assert_cmpuint(SPINO_VALUETYPE, ==, SPINO_TYPE_VALUETYPE);
    g_autoptr(SpinoDocNode) node = spino_docnode_new();
    spino_docnode_set_object(node);
    spino_docnode_add_int_member(node, "low", G_MININT64);
    spino_docnode_add_int_member(node, "high", G_MAXINT64);
    spino_docnode_add_uint_member(node, "unsigned", G_MAXUINT64);
    spino_docnode_add_uint_member(node, "qty", G_GUINT64_CONSTANT(5000000000));
    spino_docnode_add_string_member(node, "city", "Sydney");
    g_autoptr(SpinoDocView) view = spino_docnode_get_view(node);
    g_assert_cmpint(spino_docview_get_int_member(view, "low"), ==, G_MININT64);
    g_assert_cmpint(spino_docview_get_int_member(view, "high"), ==, G_MAXINT64);
    g_assert_cmpuint(spino_docview_get_uint_member(view, "unsigned"), ==, G_MAXUINT64);
    g_assert_cmpint(spino_docview_get_int_member(view, "qty"), ==, G_GINT64_CONSTANT(5000000000));
    g_assert_cmpint(spino_docview_get_int_member(view, "unsigned"), ==, -1);
    g_assert_cmpuint(spino_docview_get_uint_member(view, "low"), ==, 0);
    g_assert_null(spino_docview_get_string_member(view, "absent"));
    g_assert_null(spino_docview_get_member(view, "absent"));
    spino_docnode_add_bool_member(node, "done", TRUE);
    spino_docnode_add_double_member(node, "price", 2.5);
    g_assert_true(spino_docview_get_bool_member(view, "done"));
    g_assert_cmpfloat(spino_docview_get_double_member(view, "price"), ==, 2.5);

    g_autofree gchar *city = spino_docview_get_string_member(view, "city");
    g_autoptr(SpinoDocView) field = spino_docview_get_member(view, "city");
    g_autofree gchar *text = spino_docview_get_string(field);
    spino_docnode_from_view(node, view);
    g_assert_cmpint(spino_docview_get_member_type(view, "city"), ==, SPINO_VALUETYPE_STRING);
    spino_docnode_from_view(node, field);
    g_autofree gchar *copied = spino_docview_get_string(view);
    g_assert_cmpstr(copied, ==, "Sydney");
    spino_docnode_set_null(node);
    g_assert_cmpstr(city, ==, "Sydney");
    g_assert_cmpstr(text, ==, "Sydney");
    spino_docnode_from_json(node, "[1]");
    g_assert_null(spino_docview_get_element(view, G_MAXSIZE));
#if GLIB_SIZEOF_SIZE_T > 4
    g_assert_null(spino_docview_get_element(view, G_GUINT64_CONSTANT(4294967296)));
#endif
}

static void test_collection(void)
{
    g_autoptr(SpinoDatabase) db = spino_database_new();
    g_autoptr(SpinoCollection) rows = spino_database_get_collection(db, "rows");
    g_autoptr(SpinoDocNode) patch = spino_docnode_new();
    spino_docnode_from_json(patch, "{\"qty\":5000000000}");
    spino_collection_update_node(rows, "{}", patch);
    g_assert_null(spino_collection_find_one_view(rows, "{}"));
    g_autoptr(SpinoCursor) empty = spino_collection_find(rows, "{}");
    g_assert_null(spino_cursor_next_view(empty));
    g_assert_null(spino_cursor_next(empty));

    spino_collection_append(rows, "{}");
    spino_collection_append(rows, "{}");
    spino_collection_update_node(rows, "{_id:0}", patch);
    spino_collection_update_node(rows, "{_id:1}", patch);
    g_autoptr(SpinoDocView) source = spino_docnode_get_view(patch);
    g_assert_cmpuint(spino_docview_get_uint_member(source, "qty"), ==, G_GUINT64_CONSTANT(5000000000));
    g_autoptr(GError) error = NULL;
    g_autofree gchar *query = spino_bind_query("{qty:?}", "[5000000000]", &error);
    g_assert_no_error(error);
    g_assert_cmpstr(query, ==, "{qty:5000000000}");
    g_autoptr(SpinoCursor) cursor = spino_collection_find(rows, query);
    spino_cursor_set_limit(cursor, 1);
    g_autoptr(SpinoDocView) first = spino_cursor_next_view(cursor);
    g_assert_nonnull(first);
    g_assert_null(spino_cursor_next_view(cursor));
    spino_cursor_set_limit(cursor, G_MAXSIZE);
    g_assert_cmpuint(spino_cursor_count(cursor), ==, 2);
    g_assert_nonnull(spino_cursor_next(cursor));
    g_assert_null(spino_cursor_next_view(cursor));
}

static void test_errors(void)
{
    g_autoptr(SpinoDatabase) db = spino_database_new();
    g_autoptr(SpinoCollection) rows = spino_database_get_collection(db, "rows");
    g_autoptr(GError) error = NULL;
    g_assert_null(spino_bind_query("{n:?}", "[{}]", &error));
    g_assert_error(error, SPINO_ERROR, SPINO_ERROR_QUERY);
    g_clear_error(&error);
    g_assert_null(spino_bind_query("{n:?}", "[", &error));
    g_assert_error(error, SPINO_ERROR, SPINO_ERROR_DOCUMENT);
    g_clear_error(&error);
    g_test_expect_message(NULL, G_LOG_LEVEL_WARNING, "*escape sequence*");
    g_assert_null(spino_unescape("\\q"));
    g_test_expect_message(NULL, G_LOG_LEVEL_WARNING, "*null character*");
    g_assert_null(spino_unescape("A\\u0000B"));
    g_test_assert_expected_messages();
    g_assert_false(spino_collection_append_checked(rows, "[]", &error));
    g_assert_error(error, SPINO_ERROR, SPINO_ERROR_DOCUMENT);
    g_clear_error(&error);
    g_assert_true(spino_collection_append_checked(rows, "{}", &error));
    g_assert_true(spino_collection_update_checked(rows, "{}", "{\"n\":2}", &error));
    g_assert_false(spino_collection_upsert_checked(rows, "{n:}", "{}", &error));
    g_assert_error(error, SPINO_ERROR, SPINO_ERROR_QUERY);
    g_clear_error(&error);
    g_assert_cmpuint(spino_collection_get_size(rows), ==, 1);
    g_autofree gchar *result = spino_database_execute(db, "{\"cmd\":\"count\"}");
    g_assert_cmpstr(result, ==, "{\"r\":1,\"count\":1}");
    g_test_expect_message(NULL, G_LOG_LEVEL_WARNING, "*Error executing command*");
    g_assert_null(spino_database_execute(db, "{"));
    g_test_assert_expected_messages();
}

static void test_persistence(void)
{
    g_autoptr(SpinoDatabase) db = spino_database_new();
    g_autoptr(SpinoDatabase) restored = spino_database_new();
    g_autoptr(GError) error = NULL;
    g_autofree gchar *dir = g_dir_make_tmp("spinodb-XXXXXX", &error);
    g_assert_no_error(error);
    g_autofree gchar *path = g_build_filename(dir, "snapshot.db", NULL);
    g_assert_false(spino_database_load_checked(db, path, &error));
    g_assert_error(error, SPINO_ERROR, SPINO_ERROR_LOAD);
    g_clear_error(&error);
    g_assert_false(spino_database_save_checked(db, dir, &error));
    g_assert_error(error, SPINO_ERROR, SPINO_ERROR_SAVE);
    g_clear_error(&error);
    spino_database_set_int_value(db, "i", G_MININT64);
    spino_database_set_uint_value(db, "u", G_MAXUINT64);
    g_assert_true(spino_database_save_checked(db, path, &error));
    g_assert_true(spino_database_load_checked(restored, path, &error));
    g_assert_no_error(error);
    g_assert_cmpint(spino_database_get_int_value(restored, "i"), ==, G_MININT64);
    g_assert_cmpuint(spino_database_get_uint_value(restored, "u"), ==, G_MAXUINT64);
    g_assert_cmpint(g_remove(path), ==, 0);
    g_assert_cmpint(g_rmdir(dir), ==, 0);
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/spino/values", test_values);
    g_test_add_func("/spino/collection", test_collection);
    g_test_add_func("/spino/errors", test_errors);
    g_test_add_func("/spino/persistence", test_persistence);
    return g_test_run();
}
