#include "http.h"
#include "config.h"
#include "sqlite.h"
#include "books.h"
#include <string.h>

static int hex(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* Decode the single title parameter. Search text is limited to 128 bytes. */
static int decode(const char *input, char *title)
{
    size_t used = 0;
    while (*input) {
        unsigned char c = (unsigned char)*input++;
        if (c == '%') {
            if (!input[0] || !input[1] || hex(input[0]) < 0 || hex(input[1]) < 0) return 0;
            c = (unsigned char)(hex(input[0]) * 16 + hex(input[1]));
            input += 2;
        } else if (c == '+') c = ' ';
        if (c < 32 || c == 127 || used == 128) return 0;
        title[used++] = (char)c;
    }
    title[used] = 0;
    return used != 0;
}

void handle_books_search(int client, const char *method, const char *query)
{
    if (strcmp(method, "GET")) { reply_allowed(client, "GET"); return; }
    char title[129];
    if (strncmp(query, "title=", 6) || strchr(query, '&') || strchr(query, '#') ||
        !decode(query + 6, title)) {
        reply(client, 400, "Bad Request", "{\"error\":\"provide one nonempty title parameter, up to 128 bytes\"}");
        return;
    }
    /* instr makes % and _ literal characters, not LIKE wildcards. lower folds ASCII. */
    const char *sql = "SELECT json_group_array(json(book)) FROM (SELECT " BOOK_JSON
        " AS book FROM books WHERE instr(lower(COALESCE(Book_Title,'')),lower(:title)) > 0 "
        "ORDER BY rowid LIMIT :limit)";
    char json[BOOKS_JSON_SIZE];
    int error = books_query(sql, title, NULL, 0, json, sizeof(json));
    if (error)
        reply(client, error, error == 503 ? "Service Unavailable" : "Bad Gateway",
              "{\"error\":\"SQLite search failed\"}");
    else
        reply(client, 200, "OK", json);
}
