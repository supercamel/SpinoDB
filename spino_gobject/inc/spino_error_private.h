#ifndef SPINO_ERROR_PRIVATE_H
#define SPINO_ERROR_PRIVATE_H

#include "spino_error.h"
#include "cppsrc/collection.h"

namespace {
template<class Operation>
gboolean checked_operation(GError **error, Operation operation)
{
    try {
        return operation();
    } catch (const Spino::parse_error &e) {
        g_set_error_literal(error, SPINO_ERROR, SPINO_ERROR_QUERY, e.what());
    } catch (const Spino::json_parse_error &e) {
        g_set_error_literal(error, SPINO_ERROR, SPINO_ERROR_DOCUMENT, e.what());
    } catch (const std::exception &e) {
        g_set_error_literal(error, SPINO_ERROR, SPINO_ERROR_FAILED, e.what());
    } catch (...) {
        g_set_error_literal(error, SPINO_ERROR, SPINO_ERROR_FAILED, "Database operation failed");
    }
    return FALSE;
}

// Preserve the void entry points for existing callers.
void warn_on_error(GError *error)
{
    if (error) {
        g_warning("%s", error->message);
        g_error_free(error);
    }
}
}

#endif
