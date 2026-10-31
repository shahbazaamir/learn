#define _POSIX_C_SOURCE 200809L
#include "config.h"
#include "redis.h"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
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

int redis_command(const char *command, const char *key, const char *value,
                  const char *option, char *json, size_t capacity)
{
    if (strcmp(command, "GET") && strcmp(command, "SET") && strcmp(command, "DEL")) return -1;
    if (strcmp(command, "SET") == 0 && !value) return -1;
    if (option && (strcmp(command, "SET") ||
        (strcmp(option, "NX") && strcmp(option, "XX")))) return -1;
    int output[2];
    if (pipe(output) < 0) return -1;
    char port[6];
    snprintf(port, sizeof(port), "%d", REDIS_PORT);
    pid_t child = fork();
    if (child == 0) {
        close(output[0]);
        if (dup2(output[1], STDOUT_FILENO) < 0) _exit(127);
        close(output[1]);
        int null = open("/dev/null", O_RDWR);
        if (null < 0 || dup2(null, STDIN_FILENO) < 0 ||
            dup2(null, STDERR_FILENO) < 0) _exit(127);
        if (null > STDERR_FILENO) close(null);
        /* No shell: keys and values are passed literally, not interpreted as code.
         * -e reports Redis errors via exit status; --json handles string escaping. */
        execlp(REDIS_CLI, REDIS_CLI, "-h", REDIS_HOST, "-p", port,
               "-e", "-2", "--json", command, key, value, option, (char *)NULL);
        _exit(127);
    }
    close(output[1]);
    if (child < 0) { close(output[0]); return -1; }
    long long deadline = milliseconds() + REDIS_TIMEOUT_MS;
    size_t used = 0;
    int complete = 0, status;
    while (used + 1 < capacity) {
        long long remaining = deadline - milliseconds();
        if (remaining <= 0) break;
        struct pollfd fd = {output[0], POLLIN, 0};
        int ready = poll(&fd, 1, (int)remaining);
        if (ready < 0 && errno == EINTR) continue;
        if (ready <= 0) break;
        ssize_t n = read(output[0], json + used, capacity - used - 1);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) { complete = n == 0; break; }
        used += (size_t)n;
    }
    close(output[0]);
    if (!complete) kill(child, SIGKILL);
    /* Keep the deadline active even if a child closes stdout before it exits. */
    for (;;) {
        pid_t done = waitpid(child, &status, WNOHANG);
        if (done == child) break;
        if (done < 0) { if (errno == EINTR) continue; return -1; }
        if (milliseconds() >= deadline) {
            kill(child, SIGKILL);
            while (waitpid(child, &status, 0) < 0)
                if (errno != EINTR) return -1;
            return -1;
        }
        struct timespec pause = {0, 1000000};
        nanosleep(&pause, NULL);
    }
    if (!complete || !WIFEXITED(status) || WEXITSTATUS(status)) return -1;
    if (used && json[used - 1] == '\n') --used;
    json[used] = '\0';
    return used ? 0 : -1;
}
