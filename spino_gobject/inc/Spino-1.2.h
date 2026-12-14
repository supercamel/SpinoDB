#ifndef SPINO_H_INCLUDED
#define SPINO_H_INCLUDED

#include "database.h"

G_BEGIN_DECLS

/**
 * spino_bind_query:
 * @query: trusted query with a ? for each literal parameter
 * @params_json: JSON array of string, number or boolean values
 * @error: return location for a #GError
 *
 * Returns: (transfer full) (nullable): a query string to free with g_free(), or %NULL on error
 */
gchar* spino_bind_query(const gchar* query, const gchar* params_json, GError** error);

/**
 * spino_escape:
 * @str: a string to escape
 * Returns: (transfer full):
 */
gchar* spino_escape(const gchar* str);

/**
 * spino_unescape:
 * @str: a string to unescape
 * Returns: (transfer full) (nullable): the decoded string, or %NULL for invalid
 *   input or a result containing an embedded null character
 */
gchar* spino_unescape(const gchar* str);

G_END_DECLS

#endif

