#include "collection_private.h"
#include "spino_error_private.h"
#include "cursor_private.h"
#include "document_node_private.h"
#include "document_viewer_private.h"

G_BEGIN_DECLS

G_DEFINE_TYPE(SpinoCollection, spino_collection, G_TYPE_OBJECT)

SpinoCollection *spino_collection_new(Spino::Collection *c)
{
    SpinoCollection *col = (SpinoCollection *)g_object_new(SPINO_TYPE_COLLECTION, NULL);
    col->priv = c;
    return col;
}

static void spino_collection_class_init(SpinoCollectionClass *klass)
{
}

static void spino_collection_init(SpinoCollection *self)
{
}

gchar *spino_collection_get_name(SpinoCollection *self)
{
    return g_strdup(self->priv->get_name().c_str());
}

void spino_collection_create_index(SpinoCollection *self, const gchar *name)
{
    self->priv->create_index(name);
}

void spino_collection_drop_index(SpinoCollection *self, const gchar *name)
{
    self->priv->drop_index(name);
}

static bool accepted_document(bool accepted, GError **error)
{
    if (!accepted)
        g_set_error_literal(error, SPINO_ERROR, SPINO_ERROR_DOCUMENT,
                            "Expected an object with an optional unsigned _id");
    return accepted;
}

gboolean spino_collection_append_checked(SpinoCollection *self, const gchar *doc, GError **error)
{
    return checked_operation(error, [&] {
        return accepted_document(self->priv->append(doc), error);
    });
}

void spino_collection_append(SpinoCollection *self, const gchar *doc)
{
    GError *error = nullptr;
    spino_collection_append_checked(self, doc, &error);
    warn_on_error(error);
}

gboolean spino_collection_upsert_checked(SpinoCollection *self, const gchar *query, const gchar *doc, GError **error)
{
    return checked_operation(error, [&] {
        return accepted_document(self->priv->upsert(query, doc), error);
    });
}

void spino_collection_upsert(SpinoCollection *self, const gchar *query, const gchar *doc)
{
    GError *error = nullptr;
    spino_collection_upsert_checked(self, query, doc, &error);
    warn_on_error(error);
}

gboolean spino_collection_update_checked(SpinoCollection *self, const gchar *query, const gchar *doc, GError **error)
{
    return checked_operation(error, [&] {
        return accepted_document(self->priv->update(query, doc), error);
    });
}

void spino_collection_update(SpinoCollection *self, const gchar *query, const gchar *doc)
{
    GError *error = nullptr;
    spino_collection_update_checked(self, query, doc, &error);
    warn_on_error(error);
}

// Append and upsert move the document. Update only borrows the patch.
static gboolean write_node(SpinoCollection *self, const gchar *query, SpinoDocNode *doc,
                           bool merge, GError **error)
{
    return checked_operation(error, [&] {
        auto *node = doc->priv;
        const auto *key = node->find_member("_id");
        if (!accepted_document(node->get_type() == Spino::DOM_NODE_TYPE_OBJECT &&
                               (!key || key->get_type() == Spino::DOM_NODE_TYPE_UINT), error))
            return false;

        if (merge) {
            self->priv->update(query, node);
        } else {
            Spino::OwnedNode replacement(Spino::dom_node_allocator.make());
            if (query)
                self->priv->upsert(query, node);
            else
                self->priv->append(node);
            doc->priv = replacement.release();
        }
        return true;
    });
}

void spino_collection_append_node(SpinoCollection *self, SpinoDocNode *doc)
{
    GError *error = nullptr;
    write_node(self, nullptr, doc, false, &error);
    warn_on_error(error);
}

void spino_collection_upsert_node(SpinoCollection *self, const gchar *query, SpinoDocNode *doc)
{
    GError *error = nullptr;
    write_node(self, query, doc, false, &error);
    warn_on_error(error);
}

void spino_collection_update_node(SpinoCollection *self, const gchar *query, SpinoDocNode *doc)
{
    GError *error = nullptr;
    write_node(self, query, doc, true, &error);
    warn_on_error(error);
}

gchar *spino_collection_find_one(SpinoCollection *self, const gchar *query)
{
    try
    {
        return g_strdup(self->priv->find_one(query).c_str());
    }
    catch (Spino::parse_error &err)
    {
        g_warning("Error parsing query: %s", err.what());
        return NULL;
    }
    catch (...)
    {
        g_warning("Unknown error parsing query");
        return NULL;
    }
}

SpinoDocView *spino_collection_find_one_view(SpinoCollection *self, const gchar *query)
{
    try
    {
        Spino::DomView *view = self->priv->find_one_dom(query);
        if (view != nullptr)
        {
            SpinoDocView *val = (SpinoDocView *)g_object_new(SPINO_TYPE_DOCVIEW, NULL);
            val->priv = view;
            return val;
        }
        return NULL;
    }
    catch (Spino::parse_error &err)
    {
        g_warning("Error parsing query: %s", err.what());
        return NULL;
    }
    catch (...)
    {
        g_warning("Unknown error parsing query");
        return NULL;
    }
}

SpinoCursor *spino_collection_find(
    SpinoCollection *self, const gchar *query)
{
    try
    {
        auto cursor = self->priv->find(query);
        return spino_cursor_new(cursor);
    }
    catch (Spino::parse_error &err)
    {
        g_warning("Error parsing query: %s", err.what());
        return NULL;
    }
    catch (...)
    {
        g_warning("Unknown error parsing query");
        return NULL;
    }
}

void spino_collection_drop_one(SpinoCollection *self, const gchar *query)
{
    try
    {
        self->priv->drop(query, 1);
    }
    catch (Spino::parse_error &err)
    {
        g_warning("Error parsing query: %s", err.what());
    }
    catch (...)
    {
        g_warning("Unknown error parsing query");
    }
}

gsize spino_collection_drop(
    SpinoCollection *self, const gchar *query)
{
    try
    {
        return self->priv->drop(query, SIZE_MAX);
    }
    catch (Spino::parse_error &err)
    {
        g_warning("Error parsing query: %s", err.what());
        return 0;
    }
    catch (...)
    {
        g_warning("Unknown error parsing query");
        return 0;
    }
}

gsize spino_collection_get_size(SpinoCollection *self)
{
    return self->priv->size();
}

G_END_DECLS
