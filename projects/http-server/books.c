#include "http.h"
#include "config.h"
#include "sqlite.h"
#include "books.h"
#include <string.h>

#define FIELD(name) "json_extract(:body, '$." name "')"
#define CHANGE(column, name) column " = CASE WHEN json_type(:body, '$." name "') IS NULL " \
    "THEN " column " ELSE " FIELD(name) " END"
#define TEXT_FIELD(name) "COALESCE(json_type(:body, '$." name "'), 'null') IN ('text','null')"

void handle_books(int client, const char *method, const char *isbn, const char *body)
{
    if (isbn && (!*isbn || strlen(isbn) > 32 || strspn(isbn,
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-") != strlen(isbn))) {
        reply(client, 400, "Bad Request", "{\"error\":\"invalid ISBN\"}"); return;
    }
    const char *sql;
    int create = !isbn && strcmp(method, "POST") == 0;
    int update = isbn && strcmp(method, "PUT") == 0;
    int remove = isbn && strcmp(method, "DELETE") == 0;
    if (strcmp(method, "GET") == 0) {
        sql = isbn ? "SELECT " BOOK_JSON " FROM books WHERE ISBN = :isbn" :
            "SELECT json_group_array(json(book)) FROM "
            "(SELECT " BOOK_JSON " AS book FROM books ORDER BY rowid LIMIT :limit)";
    } else if (create) {
        sql = "INSERT INTO books (ISBN, Book_Title, Book_Author, Year_Of_Publication, "
              "Publisher, Image_URL_S, Image_URL_M, Image_URL_L) SELECT "
              FIELD("isbn") "," FIELD("title") "," FIELD("author") "," FIELD("publication_year") ","
              FIELD("publisher") "," FIELD("image_url_s") "," FIELD("image_url_m") "," FIELD("image_url_l")
              " WHERE NOT EXISTS (SELECT 1 FROM books WHERE ISBN = " FIELD("isbn") ") RETURNING " BOOK_JSON;
    } else if (update) {
        sql = "UPDATE books SET " CHANGE("Book_Title", "title") "," CHANGE("Book_Author", "author") ","
              CHANGE("Year_Of_Publication", "publication_year") "," CHANGE("Publisher", "publisher") ","
              CHANGE("Image_URL_S", "image_url_s") "," CHANGE("Image_URL_M", "image_url_m") ","
              CHANGE("Image_URL_L", "image_url_l") " WHERE ISBN = :isbn RETURNING " BOOK_JSON;
    } else if (remove) {
        sql = "DELETE FROM books WHERE ISBN = :isbn RETURNING " BOOK_JSON;
    } else {
        reply_allowed(client, isbn ? "GET, PUT, DELETE" : "GET, POST"); return;
    }
    char json[BOOKS_JSON_SIZE];
    if (create || update) {
        if (!body || !*body) {
            reply(client, 400, "Bad Request", "{\"error\":\"JSON object required\"}"); return;
        }
        const char *validation = "SELECT CASE WHEN "
            TEXT_FIELD("title") " AND " TEXT_FIELD("author") " AND " TEXT_FIELD("publisher") " AND "
            TEXT_FIELD("image_url_s") " AND " TEXT_FIELD("image_url_m") " AND " TEXT_FIELD("image_url_l")
            " AND COALESCE(json_type(:body,'$.publication_year'),'null') IN ('text','integer','null') "
            "AND (:isbn IS NOT NULL OR (json_type(:body,'$.isbn') = 'text' AND "
            "length(" FIELD("isbn") ") BETWEEN 1 AND 32 AND " FIELD("isbn") " NOT GLOB '*[^A-Za-z0-9-]*')) "
            "THEN 'true' ELSE 'false' END";
        int error = books_query(validation, isbn, body, 0, json, sizeof(json));
        if (error || strcmp(json, "true")) {
            reply(client, error ? error : 400, error && error != 400 ? "Database Error" : "Bad Request",
                  "{\"error\":\"invalid book data or database unavailable\"}"); return;
        }
    }
    int error = books_query(sql, isbn, (create || update) ? body : NULL,
                            create || update || remove, json, sizeof(json));
    if (create && error == 404) error = 409;
    if (error) {
        const char *reason = error == 404 ? "Not Found" : error == 409 ? "Conflict" :
                             error == 400 ? "Bad Request" : error == 503 ? "Service Unavailable" : "Bad Gateway";
        const char *message = error == 404 ? "{\"error\":\"book not found\"}" :
                              error == 409 ? "{\"error\":\"ISBN already exists\"}" :
                              "{\"error\":\"SQLite request failed\"}";
        reply(client, error, reason, message);
    } else {
        reply(client, create ? 201 : 200, create ? "Created" : "OK", json);
    }
}
