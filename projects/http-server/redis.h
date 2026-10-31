#ifndef CACHE_REDIS_H
#define CACHE_REDIS_H
#include <stddef.h>

/* Execute GET, SET (optional NX/XX), or DEL; return zero with its JSON reply. */
int redis_command(const char *command, const char *key, const char *value,
                  const char *option, char *json, size_t capacity);
#endif
