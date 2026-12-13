#include "cursor_private.h"
#include <new>

#include "document_viewer_private.h"
G_BEGIN_DECLS


G_DEFINE_TYPE(SpinoCursor, spino_cursor, G_TYPE_OBJECT)


static void spino_cursor_finalize(GObject* object) 
{
    SpinoCursor* self = (SpinoCursor*)(object);
    std::destroy_at(&self->priv);
    G_OBJECT_CLASS(spino_cursor_parent_class)->finalize(object);
}


static void spino_cursor_class_init(SpinoCursorClass* klass) 
{
    GObjectClass* gobject_class = G_OBJECT_CLASS(klass);
    gobject_class->finalize = spino_cursor_finalize; 
}

static void spino_cursor_init(SpinoCursor* self) 
{
    new (&self->priv) std::shared_ptr<Spino::Cursor>();
}

SpinoCursor* spino_cursor_new(shared_ptr<Spino::Cursor> cursor)
{
    SpinoCursor* cur = (SpinoCursor*)g_object_new(SPINO_TYPE_CURSOR, NULL);
    cur->priv = cursor;
    return cur;
}

const gchar* spino_cursor_next(SpinoCursor* self)
{
    return self->priv->next();
}

SpinoDocView* spino_cursor_next_view(SpinoCursor* self)
{
    auto *row = self->priv->next_dom();
    if (!row)
        return nullptr;
    SpinoDocView* nxt = (SpinoDocView*)g_object_new(SPINO_TYPE_DOCVIEW, NULL);
    nxt->priv = row;
    return nxt;
}

gboolean spino_cursor_has_next(SpinoCursor* self) 
{
    return self->priv->has_next();
}

void spino_cursor_set_limit(SpinoCursor* self, gsize limit)
{
    self->priv->set_limit(limit);
}

gsize spino_cursor_count(SpinoCursor* self)
{
    return self->priv->count();
}

gchar* spino_cursor_run_script(SpinoCursor* self, const gchar* script)
{
    return g_strdup(self->priv->run_script(script).c_str());
}

G_END_DECLS
