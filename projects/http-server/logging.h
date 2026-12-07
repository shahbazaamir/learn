#ifndef HTTP_LOGGING_H
#define HTTP_LOGGING_H

/* Default hooks do nothing; linking logging.c supplies their implementation. */
void logging_begin(void);
void logging_request(const char *request);
void logging_response(int status);
void logging_end(void);
void logging_backend(const char *name, int status, const char *detail);
#endif
