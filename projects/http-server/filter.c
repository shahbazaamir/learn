#include "http.h"
#include <stdio.h>
#include <string.h>

void handle_request(int client, char *request)
{
    char *body = strstr(request, "\r\n\r\n");
    char *end = strstr(request, "\r\n");
    char method[16], path[256], version[16], extra;
    if (!end) {
        reply(client, 400, "Bad Request", "{\"error\":\"bad request\"}");
        return;
    }
    *end = '\0';
    if (sscanf(request, "%15s %255s %15s %c", method, path, version, &extra) != 3 ||
        (strcmp(version, "HTTP/1.1") && strcmp(version, "HTTP/1.0"))) {
        reply(client, 400, "Bad Request", "{\"error\":\"bad request\"}");
        return;
    }
    if (strncmp(path, "/books?", 7) == 0) {
        handle_books_search(client, method, path + 7);
        return;
    }
    if (strcmp(path, "/books") == 0 || strncmp(path, "/books/", 7) == 0) {
        handle_books(client, method, path[6] == '/' ? path + 7 : NULL, body ? body + 4 : NULL);
        return;
    }
    if (strncmp(path, "/cache/", 7) == 0) {
        handle_cache(client, method, path + 7, body ? body + 4 : NULL);
        return;
    }
    static const struct {
        const char *path;
        void (*handler)(int);
    } routes[] = {
        {"/live", handle_live},
        {"/ready", handle_ready},
        {"/health", handle_health}
    };
    for (size_t i = 0; i < sizeof(routes) / sizeof(routes[0]); ++i) {
        if (strcmp(path, routes[i].path)) continue;
        if (strcmp(method, "GET"))
            reply(client, 405, "Method Not Allowed", "{\"error\":\"GET only\"}");
        else
            routes[i].handler(client);
        return;
    }
    reply(client, 404, "Not Found", "{\"error\":\"not found\"}");
}
