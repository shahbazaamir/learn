#include "logging.h"

/* GCC/Clang weak definitions are replaced by logging.c's strong definitions. */
__attribute__((weak)) void logging_begin(void) {}
__attribute__((weak)) void logging_request(const char *request) { (void)request; }
__attribute__((weak)) void logging_response(int status) { (void)status; }
__attribute__((weak)) void logging_end(void) {}
__attribute__((weak)) void logging_backend(const char *name, int status, const char *detail)
{
    (void)name; (void)status; (void)detail;
}
