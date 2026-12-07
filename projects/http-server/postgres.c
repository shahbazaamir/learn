#define _POSIX_C_SOURCE 200809L
#include "config.h"
#include "postgres.h"
#include "logging.h"
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static long long milliseconds(void)
{
    struct timespec time;
    clock_gettime(CLOCK_MONOTONIC, &time);
    return (long long)time.tv_sec * 1000 + time.tv_nsec / 1000000;
}

int postgres_query(const char *sql, const char *id, const char *body,
                   char *json, size_t capacity)
{
    /* Temporary streams avoid pipe deadlocks when sending SQL and collecting JSON. */
    FILE *input = tmpfile(), *output = tmpfile(), *errors = tmpfile();
    int result = 503, status;
    char message[2048] = {0};
    const char *failure = "psql could not start or temporary-file I/O failed";
    if (!input || !output || !errors) goto cleanup;
    char id_argument[32], body_argument[CACHE_VALUE_MAX + 6];
    int n = snprintf(id_argument, sizeof(id_argument), "id=%s", id ? id : "");
    int m = snprintf(body_argument, sizeof(body_argument), "body=%s", body ? body : "");
    if (n < 0 || (size_t)n >= sizeof(id_argument) ||
        m < 0 || (size_t)m >= sizeof(body_argument)) { result = 400; goto cleanup; }
    if (fprintf(input, "SET statement_timeout = %d;\n%s\n", POSTGRES_TIMEOUT_MS, sql) < 0 ||
        fflush(input) != 0 || fseek(input, 0, SEEK_SET) != 0) goto cleanup;
    pid_t child = fork();
    if (child == 0) {
        if (dup2(fileno(input), STDIN_FILENO) < 0 ||
            dup2(fileno(output), STDOUT_FILENO) < 0 ||
            dup2(fileno(errors), STDERR_FILENO) < 0) _exit(127);
        fclose(input); fclose(output); fclose(errors);
        setenv("PGCONNECT_TIMEOUT", "2", 0);
        setenv("PGCLIENTENCODING", "UTF8", 1);
        /* -X ignores psqlrc; -w never prompts for a password; -f - reads the
         * trusted script from stdin, where :'id' / :'body' are safely quoted. */
        execlp(POSTGRES_CLI, POSTGRES_CLI, "-X", "-qAt", "-w",
               "-v", "ON_ERROR_STOP=1", "-v", "VERBOSITY=verbose",
               "-v", id_argument, "-v", body_argument, "-f", "-", (char *)NULL);
        perror("exec psql");
        _exit(127);
    }
    if (child < 0) goto cleanup;
    long long deadline = milliseconds() + POSTGRES_TIMEOUT_MS;
    for (;;) {
        pid_t done = waitpid(child, &status, WNOHANG);
        if (done == child) break;
        if (done < 0) { if (errno == EINTR) continue; goto cleanup; }
        if (milliseconds() >= deadline) {
            failure = "psql subprocess deadline exceeded";
            kill(child, SIGKILL);
            while (waitpid(child, &status, 0) < 0 && errno == EINTR) {}
            goto cleanup;
        }
        struct timespec pause = {0, 1000000};
        nanosleep(&pause, NULL);
    }
    if (!WIFEXITED(status)) { failure = "psql terminated by a signal"; goto cleanup; }
    if (WEXITSTATUS(status)) {
        failure = "psql exited with an error";
        rewind(errors);
        size_t count = fread(message, 1, sizeof(message) - 1, errors);
        message[count] = 0;
        char *state = strstr(message, "ERROR:");
        if (state) {
            state += 6;
            while (*state == ' ' || *state == '\t') ++state;
            result = strncmp(state, "23505", 5) == 0 ? 409 :
                     (strncmp(state, "22", 2) == 0 || strncmp(state, "23", 2) == 0) ? 400 :
                     strncmp(state, "57014", 5) == 0 ? 503 : 502;
        }
        goto cleanup;
    }
    rewind(output);
    size_t length = fread(json, 1, capacity - 1, output);
    if (ferror(output) || fgetc(output) != EOF) {
        failure = "PostgreSQL output read failed or JSON response exceeds buffer";
        result = 502; goto cleanup;
    }
    while (length && (json[length - 1] == '\n' || json[length - 1] == '\r')) --length;
    json[length] = 0;
    result = length ? 0 : 502;
    if (!length) failure = "psql returned empty output";
cleanup:
    if (result) {
        if (!*message && errors) {
            rewind(errors);
            size_t count = fread(message, 1, sizeof(message) - 1, errors);
            message[count] = 0;
        }
        logging_backend("postgres", result, *message ? message : failure);
    }
    if (input) fclose(input);
    if (output) fclose(output);
    if (errors) fclose(errors);
    return result;
}
