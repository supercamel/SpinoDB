#ifndef GSPINO_COLLECTION_H_INCLUDED
#define GSPINO_COLLECTION_H_INCLUDED

#include <glib-object.h>
#include <stdint.h>
#include "spino_error.h"
#include "cursor.h"
#include "document_node.h"

G_BEGIN_DECLS

#define SPINO_TYPE_COLLECTION (spino_collection_get_type())

G_DECLARE_FINAL_TYPE(SpinoCollection, spino_collection, Spino, Collection, GObject)

/**
 * spino_collection_get_name:
 * @self: the self
 * Returns: (transfer full):
 */
gchar* spino_collection_get_name(SpinoCollection* self);
void spino_collection_create_index(SpinoCollection* self, const gchar* name);
void spino_collection_drop_index(SpinoCollection* self, const gchar* name);
void spino_collection_append(SpinoCollection* self, const gchar* doc);
gboolean spino_collection_append_checked(SpinoCollection* self, const gchar* doc, GError** error);
void spino_collection_append_node(SpinoCollection* self, SpinoDocNode* node);

void spino_collection_upsert(SpinoCollection* self, const gchar* query, const gchar* doc);
gboolean spino_collection_upsert_checked(SpinoCollection* self, const gchar* query, const gchar* doc, GError** error);
void spino_collection_upsert_node(SpinoCollection* self, const gchar* query, SpinoDocNode* doc);

void spino_collection_update(SpinoCollection* self, const gchar* query, const gchar* doc);
gboolean spino_collection_update_checked(SpinoCollection* self, const gchar* query, const gchar* doc, GError** error);
/* The patch remains owned by the caller and may be reused. */
void spino_collection_update_node(SpinoCollection* self, const gchar* query, SpinoDocNode* doc);

/**
 * spino_collection_find_one:
 * @self: the self
 * @query: the query
 * Returns: (transfer full) (nullable): JSON, an empty string on no match, or %NULL on error.
 */
gchar* spino_collection_find_one(SpinoCollection* self, const gchar* query);

/**
 * spino_collection_find_one_view:
 * @self: the self
 * @query: the query
 * Returns: (transfer full) (nullable): The matching view or %NULL.
 */
SpinoDocView* spino_collection_find_one_view(SpinoCollection* self, const gchar* query);

/**
 * spino_collection_find:
 * @self: the self
 * @query: the query string
 * Returns: (transfer full) (nullable): A cursor or %NULL on error.
 */
SpinoCursor* spino_collection_find(SpinoCollection* self, const gchar* query);

void spino_collection_drop_one(SpinoCollection* self, const gchar* query);
gsize spino_collection_drop(SpinoCollection* self, const gchar* query);

gsize spino_collection_get_size(SpinoCollection* self);


G_END_DECLS

#endif


