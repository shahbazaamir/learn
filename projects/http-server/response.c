#include "http.h"
#include "logging.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>

static int send_all(int client, const char *data, size_t length)
{
    size_t sent = 0;
    while (sent < length) {
        ssize_t n = send(client, data + sent, length - sent, 0);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return -1;
        sent += (size_t)n;
    }
    return 0;
}

static void respond(int client, int status, const char *reason,
                    const char *body, const char *extra)
{
    char header[256];
    int length = snprintf(header, sizeof(header),
        "HTTP/1.1 %d %s\r\nContent-Type: application/json\r\n"
        "Content-Length: %zu\r\nConnection: close\r\n%s\r\n",
        status, reason, strlen(body), extra);
    if (length < 0 || (size_t)length >= sizeof(header)) return;
    logging_response(status);
    if (send_all(client, header, (size_t)length) == 0)
        send_all(client, body, strlen(body));
}

void reply(int client, int status, const char *reason, const char *body)
{
    respond(client, status, reason, body, status == 405 ? "Allow: GET\r\n" : "");
}

void reply_allowed(int client, const char *methods)
{
    char extra[64];
    int length = snprintf(extra, sizeof(extra), "Allow: %s\r\n", methods);
    if (length < 0 || (size_t)length >= sizeof(extra)) return;
    respond(client, 405, "Method Not Allowed", "{\"error\":\"method not allowed\"}", extra);
}
