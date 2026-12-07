#ifndef BOOKS_SQLITE_H
#define BOOKS_SQLITE_H
#include <stddef.h>

/* Bind key as :isbn or :title; execute trusted SQL; return an HTTP error or 0. */
int books_query(const char *sql, const char *key, const char *body, int write,
                char *json, size_t capacity);
#endif
