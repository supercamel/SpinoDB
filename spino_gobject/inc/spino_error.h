#ifndef SPINO_ERROR_H
#define SPINO_ERROR_H

#include <glib-object.h>

G_BEGIN_DECLS

typedef enum {
    SPINO_ERROR_FAILED,
    SPINO_ERROR_DOCUMENT,
    SPINO_ERROR_QUERY,
    SPINO_ERROR_SAVE,
    SPINO_ERROR_LOAD
} SpinoError;

#define SPINO_ERROR (spino_error_quark())
GQuark spino_error_quark(void);

G_END_DECLS

#endif
