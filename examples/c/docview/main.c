#include <stdio.h>
#include <Spino-1.2.h>


void add_entries(SpinoCollection* col);


int main() {
    SpinoDatabase* db = spino_database_new();

    SpinoCollection* col = spino_database_get_collection(db, "my_collection");
    spino_collection_create_index(col, "idx");

    /*
    * The JSON document schema is like this
    *
    * {
    *    "idx": number,
    *    "arr": [ number, number ... ]
    * }
    *
     */
    add_entries(col);

    // query for the document with idx: 5 and get a view of it
    // note this view is a read-only peek at the document inside the collection DOM
    // there is no copying of nodes or stringification here
    SpinoDocView* view = spino_collection_find_one_view(col, "{idx: 5}");
    
    /*
     * SpinoMemberIterator is used to traverse the members of a JSON object
     */
    SpinoMemberIterator* miter = spino_docview_member_begin(view);
    while (spino_member_iterator_has_next(miter)) {
        gchar* name = spino_member_iterator_get_name(miter);
        printf("name: %s\n", name);
        if (g_str_equal(name, "idx")) {
            SpinoDocView* value = spino_member_iterator_get_view(miter);
            g_assert_cmpint(spino_docview_get_int(value), ==, 5);
            g_object_unref(value);
        }
        g_free(name);
        spino_member_iterator_next(miter);
    }
    g_object_unref(miter);

    SpinoDocView* arr = spino_docview_get_member(view, "arr");
    if (spino_docview_get_value_type(arr) == SPINO_VALUETYPE_ARRAY) {
        SpinoValueIterator* iter = spino_docview_begin(arr);
        while (spino_value_iterator_has_next(iter)) {
            SpinoDocView* value = spino_value_iterator_get_view(iter);
            printf("%" G_GINT64_FORMAT " ", spino_docview_get_int(value));
            g_object_unref(value);
            spino_value_iterator_next(iter);
        }
        printf("\n");
        g_object_unref(iter);
    }
    g_object_unref(arr);
    g_object_unref(view);
    g_object_unref(col);
    g_object_unref(db);

    return 0;
}


void add_entries(SpinoCollection* col) 
{
    SpinoDocNode* doc = spino_docnode_new();
    SpinoDocNode* arr = spino_docnode_new();
    SpinoDocNode* inode = spino_docnode_new();

    for(int i = 0; i < 100; i++) {
        spino_docnode_set_object(doc);
        spino_docnode_add_int_member(doc, "idx", i);
        spino_docnode_set_array(arr);

        for(int j = 0; j < 5; j++) {
            spino_docnode_set_int(inode, j);
            spino_docnode_append(arr, inode);
        }

        spino_docnode_add_member(doc, "arr", arr);
        spino_collection_append_node(col, doc);
    }

    g_object_unref(doc);
    g_object_unref(arr);
    g_object_unref(inode);
}
