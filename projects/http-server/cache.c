#include "http.h"
#include "config.h"
#include "redis.h"
#include <string.h>

void handle_cache(int client, const char *method, const char *key, const char *value)
{
    size_t length = strlen(key);
    if (!length || length > 128 || strspn(key,
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-.:") != length) {
        reply(client, 400, "Bad Request", "{\"error\":\"invalid cache key\"}");
        return;
    }
    int get = strcmp(method, "GET") == 0;
    int add = strcmp(method, "POST") == 0;
    int update = strcmp(method, "PUT") == 0;
    int remove = strcmp(method, "DELETE") == 0;
    if (!get && !add && !update && !remove) {
        reply_allowed(client, "GET, POST, PUT, DELETE");
        return;
    }
    if ((add || update) && !value) {
        reply(client, 400, "Bad Request", "{\"error\":\"value required\"}");
        return;
    }
    char json[CACHE_JSON_SIZE];
    const char *command = get ? "GET" : remove ? "DEL" : "SET";
    /* NX adds only a missing key; XX updates only an existing key, atomically. */
    const char *option = add ? "NX" : update ? "XX" : NULL;
    if (redis_command(command, key, (add || update) ? value : NULL,
                      option, json, sizeof(json))) {
        reply(client, 503, "Service Unavailable", "{\"error\":\"Redis unavailable or reply too large; verify key before retrying\"}");
    } else if ((get || update) && strcmp(json, "null") == 0) {
        reply(client, 404, "Not Found", "{\"error\":\"key not found\"}");
    } else if (add && strcmp(json, "null") == 0) {
        reply(client, 409, "Conflict", "{\"error\":\"key already exists\"}");
    } else if (get && json[0] == '"') {
        reply(client, 200, "OK", json);
    } else if (add && strcmp(json, "\"OK\"") == 0) {
        reply(client, 201, "Created", "{\"added\":true}");
    } else if (update && strcmp(json, "\"OK\"") == 0) {
        reply(client, 200, "OK", "{\"updated\":true}");
    } else if (remove && strcmp(json, "0") == 0) {
        reply(client, 404, "Not Found", "{\"error\":\"key not found\"}");
    } else if (remove && strcmp(json, "1") == 0) {
        reply(client, 200, "OK", "{\"deleted\":true}");
    } else {
        reply(client, 502, "Bad Gateway", "{\"error\":\"unexpected Redis reply\"}");
    }
}
