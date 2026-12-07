#ifndef HTTP_H
#define HTTP_H
int serve(unsigned short port);
int read_request(int client, char *request);
void handle_request(int client, char *request);
void handle_live(int client);
void handle_ready(int client);
void handle_health(int client);
void handle_cache(int client, const char *method, const char *key, const char *value);
void handle_books(int client, const char *method, const char *isbn, const char *body);
void handle_books_search(int client, const char *method, const char *query);
void reply(int client, int status, const char *reason, const char *body);
void reply_allowed(int client, const char *methods);
#endif
