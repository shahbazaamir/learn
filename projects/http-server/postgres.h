#ifndef POSTGRES_H
#define POSTGRES_H
#include <stddef.h>

/* Return 0 with JSON on success, otherwise an HTTP error status.
 * SQL is a trusted template; id/body are quoted through psql variables. */
int postgres_query(const char *sql, const char *id, const char *body,
                   char *json, size_t capacity);
#endif
