#include "http.h"
#include "config.h"
#include <errno.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>

static int reject(int client, int status, const char *reason)
{
    reply(client, status, reason, "{\"error\":\"invalid or incomplete request\"}");
    return 0;
}

/* The caller supplies REQUEST_BUFFER_SIZE + CACHE_VALUE_MAX + 1 bytes.
 * Read headers first, then exactly Content-Length bytes, even across TCP reads. */
int read_request(int client, char *request)
{
    size_t used = 0, length = 0;
    char *end = NULL;
    request[0] = 0;
    while (!(end = strstr(request, "\r\n\r\n"))) {
        if (used == REQUEST_BUFFER_SIZE - 1)
            return reject(client, 431, "Request Header Fields Too Large");
        ssize_t n = recv(client, request + used, REQUEST_BUFFER_SIZE - 1 - used, 0);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return reject(client, n == 0 ? 400 : 408, n == 0 ? "Bad Request" : "Request Timeout");
        if (memchr(request + used, 0, (size_t)n)) return reject(client, 400, "Bad Request");
        used += (size_t)n;
        request[used] = 0;
    }
    int has_length = 0;
    char *line = strstr(request, "\r\n") + 2;
    while (line < end) {
        char *next = strstr(line, "\r\n");
        char *colon = memchr(line, ':', (size_t)(next - line));
        if (!colon) return reject(client, 400, "Bad Request");
        size_t name = (size_t)(colon - line);
        if (name == 17 && strncasecmp(line, "Transfer-Encoding", name) == 0)
            return reject(client, 400, "Bad Request");
        if (name == 6 && strncasecmp(line, "Expect", name) == 0)
            return reject(client, 417, "Expectation Failed");
        if (name == 14 && strncasecmp(line, "Content-Length", name) == 0) {
            if (has_length++) return reject(client, 400, "Bad Request");
            char *p = colon + 1;
            while (p < next && (*p == ' ' || *p == '\t')) ++p;
            if (p == next || *p < '0' || *p > '9') return reject(client, 400, "Bad Request");
            while (p < next && *p >= '0' && *p <= '9') {
                length = length * 10 + (size_t)(*p++ - '0');
                if (length > CACHE_VALUE_MAX) return reject(client, 413, "Content Too Large");
            }
            while (p < next && (*p == ' ' || *p == '\t')) ++p;
            if (p != next) return reject(client, 400, "Bad Request");
        }
        line = next + 2;
    }
    if ((strncmp(request, "PUT ", 4) == 0 || strncmp(request, "POST ", 5) == 0) && !has_length)
        return reject(client, 411, "Length Required");
    size_t total = (size_t)(end + 4 - request) + length;
    if (used > total) return reject(client, 400, "Bad Request");
    while (used < total) {
        ssize_t n = recv(client, request + used, total - used, 0);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return reject(client, n == 0 ? 400 : 408, n == 0 ? "Bad Request" : "Request Timeout");
        if (memchr(request + used, 0, (size_t)n)) return reject(client, 400, "Bad Request");
        used += (size_t)n;
    }
    request[used] = 0;
    return 1;
}
