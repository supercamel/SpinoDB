#include "Spino-1.2.h"
#include "spino_error_private.h"

#include "cppsrc/database.h"


G_BEGIN_DECLS

gchar* spino_bind_query(const gchar* query, const gchar* params_json, GError** error)
{
    gchar* result = nullptr;
    checked_operation(error, [&] {
        Spino::OwnedNode params(Spino::DomNode::from_json(params_json));
        result = g_strdup(Spino::bind_query(query, *params).c_str());
        return TRUE;
    });
    return result;
}

gchar* spino_escape(const gchar* str)
{
    return g_strdup(Spino::escape(str).c_str());
}

gchar* spino_unescape(const gchar* str)
{
    GError* error = nullptr;
    gchar* result = nullptr;
    checked_operation(&error, [&] {
        const auto value = Spino::unescape(str);
        if (value.find('\0') != std::string::npos)
            throw Spino::parse_error("Unexpected null character in decoded string");
        result = g_strdup(value.c_str());
        return TRUE;
    });
    warn_on_error(error);
    return result;
}

G_END_DECLS

