#define _POSIX_C_SOURCE 200809L
#include "logging.h"
#include <stdio.h>
#include <time.h>

/* Strong definitions of the optional hooks in logging.h. The server is sequential. */
static struct timespec started;
static char method[16], path[256];
static int response_status;

static void timestamp(void)
{
    time_t now = time(NULL);
    struct tm utc;
    char text[32];
    gmtime_r(&now, &utc);
    strftime(text, sizeof(text), "%Y-%m-%dT%H:%M:%SZ", &utc);
    fprintf(stderr, "%s ", text);
}

/* Escape control characters to keep each log event on one line. */
static void quoted(const char *text)
{
    fputc('"', stderr);
    for (const unsigned char *p = (const unsigned char *)text; *p; ++p) {
        if (*p < 32 || *p == 127) fprintf(stderr, "\\x%02x", (unsigned int)*p);
        else {
            if (*p == '"' || *p == '\\') fputc('\\', stderr);
            fputc(*p, stderr);
        }
    }
    fputc('"', stderr);
}

void logging_begin(void)
{
    clock_gettime(CLOCK_MONOTONIC, &started);
    snprintf(method, sizeof(method), "-");
    snprintf(path, sizeof(path), "-");
    response_status = 0;
}

void logging_request(const char *request)
{
    sscanf(request, "%15s %255s", method, path);
}

void logging_response(int status)
{
    response_status = status;
}

void logging_end(void)
{
    struct timespec ended;
    clock_gettime(CLOCK_MONOTONIC, &ended);
    double elapsed = (ended.tv_sec - started.tv_sec) * 1000.0 +
                     (ended.tv_nsec - started.tv_nsec) / 1000000.0;
    timestamp();
    fputs("HTTP method=", stderr); quoted(method);
    fputs(" path=", stderr); quoted(path);
    fprintf(stderr, " status=%d elapsed_ms=%.2f\n", response_status, elapsed);
}

void logging_backend(const char *name, int status, const char *detail)
{
    timestamp();
    fputs("ERROR backend=", stderr); quoted(name);
    fprintf(stderr, " status=%d detail=", status); quoted(detail);
    fputc('\n', stderr);
}
