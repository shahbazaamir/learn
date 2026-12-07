#include "sqlite.h"
#include "config.h"
#include "logging.h"
#include <sqlite3.h>
#include <stdlib.h>
#include <string.h>

int books_query(const char *sql, const char *key, const char *body, int write,
                char *json, size_t capacity)
{
    const char *path = getenv("BOOKS_DB_PATH");
    if (!path || !*path) path = BOOKS_DB_FILE;
    sqlite3 *db = NULL;
    sqlite3_stmt *statement = NULL;
    int result = 503, transaction = 0;
    const char *detail = NULL;
    /* Never create an empty database if the path is wrong. */
    if (sqlite3_open_v2(path, &db, write ? SQLITE_OPEN_READWRITE : SQLITE_OPEN_READONLY, NULL) != SQLITE_OK) goto done;
    sqlite3_busy_timeout(db, SQLITE_BUSY_TIMEOUT_MS);
    if (body) {
        const char *check = "SELECT CASE WHEN json_valid(?1) THEN json_type(?1) = 'object' ELSE 0 END";
        if (sqlite3_prepare_v2(db, check, -1, &statement, NULL) != SQLITE_OK) goto done;
        sqlite3_bind_text(statement, 1, body, -1, SQLITE_TRANSIENT);
        if (sqlite3_step(statement) != SQLITE_ROW || !sqlite3_column_int(statement, 0)) {
            detail = "request body must be a valid JSON object";
            result = 400; goto done;
        }
        sqlite3_finalize(statement); statement = NULL;
    }
    if (write) {
        if (sqlite3_exec(db, "BEGIN IMMEDIATE", NULL, NULL, NULL) != SQLITE_OK) goto done;
        transaction = 1;
    }
    if (sqlite3_prepare_v2(db, sql, -1, &statement, NULL) != SQLITE_OK) goto done;
    int parameter = sqlite3_bind_parameter_index(statement, ":isbn");
    if (parameter) sqlite3_bind_text(statement, parameter, key, -1, SQLITE_TRANSIENT);
    parameter = sqlite3_bind_parameter_index(statement, ":title");
    if (parameter) sqlite3_bind_text(statement, parameter, key, -1, SQLITE_TRANSIENT);
    parameter = sqlite3_bind_parameter_index(statement, ":body");
    if (parameter) sqlite3_bind_text(statement, parameter, body, -1, SQLITE_TRANSIENT);
    parameter = sqlite3_bind_parameter_index(statement, ":limit");
    if (parameter) sqlite3_bind_int(statement, parameter, BOOKS_LIST_LIMIT);
    int row = sqlite3_step(statement);
    if (row == SQLITE_DONE) { result = 404; goto done; }
    if (row != SQLITE_ROW) goto done;
    const unsigned char *text = sqlite3_column_text(statement, 0);
    int length = sqlite3_column_bytes(statement, 0);
    if (!text || length <= 0 || (size_t)length >= capacity) {
        detail = "empty SQLite JSON result or response exceeds BOOKS_JSON_SIZE";
        result = 502; goto done;
    }
    memcpy(json, text, (size_t)length);
    json[length] = 0;
    if (sqlite3_step(statement) != SQLITE_DONE) goto done;
    sqlite3_finalize(statement); statement = NULL;
    if (write && sqlite3_exec(db, "COMMIT", NULL, NULL, NULL) != SQLITE_OK) goto done;
    transaction = 0;
    result = 0;
done:
    if (result && db) {
        int error = sqlite3_errcode(db);
        if (error == SQLITE_CONSTRAINT) result = 409;
        else if (error != SQLITE_OK && error != SQLITE_BUSY && error != SQLITE_LOCKED &&
                 error != SQLITE_CANTOPEN && result == 503) result = 502;
        if (result != 404) logging_backend("sqlite", result, detail ? detail : sqlite3_errmsg(db));
    }
    sqlite3_finalize(statement);
    if (transaction) sqlite3_exec(db, "ROLLBACK", NULL, NULL, NULL);
    if (db) sqlite3_close(db);
    return result;
}
