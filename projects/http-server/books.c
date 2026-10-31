#include "http.h"
#include "config.h"
#include "postgres.h"
#include <string.h>

#define STRINGIFY_(value) #value
#define STRINGIFY(value) STRINGIFY_(value)
#define COLUMNS "id, author, published_date, title"
#define INPUT "jsonb_to_record(:'body'::jsonb) AS data(id bigint, author text, published_date date, title text)"
#define RESULT(name) "SELECT COALESCE((SELECT row_to_json(" name ") FROM " name "), 'null'::json);"

void handle_books(int client, const char *method, const char *id, const char *body)
{
    if (id && (!*id || strlen(id) > 19 || strspn(id, "0123456789") != strlen(id))) {
        reply(client, 400, "Bad Request", "{\"error\":\"invalid book id\"}");
        return;
    }
    const char *sql = NULL;
    int created = 0;
    if (strcmp(method, "GET") == 0) {
        sql = id ?
            "WITH book AS (SELECT " COLUMNS " FROM books WHERE id = :'id'::bigint) " RESULT("book") :
            "SELECT COALESCE(json_agg(book ORDER BY book.id), '[]'::json) FROM "
            "(SELECT " COLUMNS " FROM books ORDER BY id LIMIT " STRINGIFY(BOOKS_LIST_LIMIT) ") book;";
    } else if (!id && strcmp(method, "POST") == 0) {
        created = 1;
        sql = "WITH book AS (INSERT INTO books (" COLUMNS ") "
              "SELECT data.id, data.author, data.published_date, data.title FROM " INPUT
              " RETURNING " COLUMNS ") " RESULT("book");
    } else if (id && strcmp(method, "PUT") == 0) {
        sql = "WITH book AS (UPDATE books AS b SET author = data.author, "
              "published_date = data.published_date, title = data.title FROM " INPUT
              " WHERE b.id = :'id'::bigint RETURNING b.id, b.author, b.published_date, b.title) " RESULT("book");
    } else if (id && strcmp(method, "DELETE") == 0) {
        sql = "WITH book AS (DELETE FROM books WHERE id = :'id'::bigint RETURNING " COLUMNS ") " RESULT("book");
    } else {
        reply_allowed(client, id ? "GET, PUT, DELETE" : "GET, POST");
        return;
    }
    if ((created || strcmp(method, "PUT") == 0) && (!body || !*body)) {
        reply(client, 400, "Bad Request", "{\"error\":\"JSON object required\"}");
        return;
    }
    char json[POSTGRES_JSON_SIZE];
    int error = postgres_query(sql, id, body, json, sizeof(json));
    if (error == 400)
        reply(client, 400, "Bad Request", "{\"error\":\"invalid book data\"}");
    else if (error == 409)
        reply(client, 409, "Conflict", "{\"error\":\"book conflicts with existing data\"}");
    else if (error)
        reply(client, error, error == 503 ? "Service Unavailable" : "Bad Gateway",
              "{\"error\":\"PostgreSQL request failed; verify book before retrying mutations\"}");
    else if (strcmp(json, "null") == 0)
        reply(client, 404, "Not Found", "{\"error\":\"book not found\"}");
    else
        reply(client, created ? 201 : 200, created ? "Created" : "OK", json);
}
