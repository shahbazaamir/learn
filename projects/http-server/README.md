# Minimal C HTTP server

GET `/live`, `/ready`, and `/health` return status JSON. The cache API uses your
existing Redis CLI. The books API uses the local `data/books.sqlite` dataset
through SQLite's C library; it no longer connects to PostgreSQL.

The native build requires a C compiler and SQLite headers/library (`-lsqlite3`).
The macOS build was checked with the installed SDK/library; no software was installed.

## Compile

From the repository root:

```sh
cd projects/http-server
sh compile.sh
```

## Run

```sh
./http-server
```

The server listens on `127.0.0.1:8081`. Stop it with Ctrl+C.

Configure the address, port, request buffer size, socket timeout, and connection
backlog in `config.h`. Redis settings, the default SQLite file, SQLite busy timeout,
books response size, and list limit are configured there too. Recompile and restart after changing these constants.
The header is included by the C files; do not compile it separately.

## Optional automatic logging

Build with the logging implementation to enable request and SQLite error logs:

```sh
sh compile.sh logging.c
./http-server
```

No log statements are needed in `books.c`, `cache.c`, or new API handlers.
The shared server/response code calls logging hooks for every request. The normal
build links no-op defaults in `logging_hooks.c`; adding `logging.c` replaces them
using GCC/Clang weak symbols. No external logging library is needed.

```sh
sh compile.sh            # No optional request/backend logging
sh compile.sh logging.c  # Enable it; restart the executable afterward
./http-server 2>server.log
```

Logs go to stderr (the terminal by default). Redirect stderr as above to save them;
watch a saved log with `tail -f server.log`. The normal startup message still goes
to stdout in either build. Merely setting an environment variable cannot enable
logging in a binary that was built without `logging.c`.

The request log records UTC time, method, path, intended HTTP status, and elapsed
milliseconds. Incomplete requests can show `-` for method/path; status `0` means
no response was generated. The hook records the intended response, not proof that
the client received every byte. SQLite failures also log their database diagnostic. Redis failures currently appear through their
HTTP response status; its CLI stderr is not captured by this logger.

For example, a missing SQLite file produces a diagnostic such as
`ERROR backend="sqlite" status=503 detail="unable to open database file"`,
followed by the HTTP access log.

Logs do not directly print request bodies, SQL templates, or environment variables.
Database diagnostics can contain database values, so treat saved logs as private.
Control characters are escaped to keep events on single lines. This small logger
assumes the existing sequential request handling.

For the M2 Docker image, include the same optional file at build time:

```sh
docker build --platform linux/arm64 --build-arg EXTRA_SOURCE=logging.c \
  -t c-http-server:m2 .
```

Stop the old container and start a new one using the Docker run command below,
then view its stderr/stdout logs:

```sh
docker logs -f c-http-server
```

### Diagnose SQLite failures

Enable logging and repeat the request. Check `BOOKS_DB_PATH` (or the default
`data/books.sqlite` relative to the server's working directory), file permissions,
and the imported column names. An absent file is rejected rather than silently
creating an empty database. GET opens the database read-only. Mutations require
write access to both the database file and its directory for SQLite journal files.

The previous `postgres.c` / `postgres.h` adapter is retained, but is not compiled
or used by the books endpoint. PG environment variables do not affect books now.

## Docker on Mac M2 (Apple Silicon)

Docker Desktop must be running. The Alpine Linux ARM64 image compiles the C
program, links SQLite, and includes `redis-cli` plus the SQLite library. Your
76 MiB books database is copied into the image. No PostgreSQL client or server
is required, and no software is installed on macOS by these instructions.

```sh
cd /Users/zainabfirdaus/git/learn/projects/http-server
docker build --platform linux/arm64 -t c-http-server:m2 .
```

For logging, add `--build-arg EXTRA_SOURCE=logging.c` to the build command.
The container copy of `config.h` binds HTTP on `0.0.0.0:8081` and points Redis to
`host.docker.internal`. Your native configuration is unchanged.

Start the container with a named volume to retain book edits across container
replacement. Docker initializes a new volume from the database included in the
image; the original SQLite file on your Mac is not modified by container writes.

```sh
docker run --rm --init --platform linux/arm64 --name c-http-server \
  -p 127.0.0.1:8081:8081 \
  --mount type=volume,source=books-data,target=/app/data \
  -e REDISCLI_AUTH \
  c-http-server:m2
```

`BOOKS_DB_PATH` defaults to `/app/data/books.sqlite` in the image. The image runs
as a non-root user and owns its initial database directory. Reusing `books-data`
preserves its existing contents; rebuilding the image does not replace an existing
volume's database. Redis stays on macOS; Docker Desktop provides
[`host.docker.internal`](https://docs.docker.com/desktop/features/networking/networking-how-tos/)
for that connection. `-e REDISCLI_AUTH` forwards the password from your terminal
if set. The default Redis port is 6379.

```sh
curl -i http://127.0.0.1:8081/live
curl -i http://127.0.0.1:8081/books
curl -i http://127.0.0.1:8081/books/0195153448
docker exec c-http-server redis-cli -h host.docker.internal -p 6379 PING
docker logs -f c-http-server
```

If your native server already uses port 8081, stop it or publish
`127.0.0.1:8082:8081` and use 8082 in curl. Stop the container with
`docker stop c-http-server`. Check usage with `docker stats c-http-server`.
Optional limits are `--memory=128m --cpus=0.5`; actual usage must be measured.

## Redis cache

The default Redis address is `127.0.0.1:6379`. Check your existing instance:

```sh
redis-cli PING
```

It should return `PONG`. If needed, start your installed `redis-server` in a
separate terminal. The HTTP server can run without Redis, but cache requests then
return `503`; the status endpoints still work.

All cache operations are implemented in `cache.c`:

| Method | Operation | Success | If the key does not exist |
| --- | --- | --- | --- |
| GET | Fetch the value | 200, JSON string | 404 |
| POST | Add a new key | 201, `{"added":true}` | Creates it |
| PUT | Update an existing key | 200, `{"updated":true}` | 404 |
| DELETE | Delete the key | 200, `{"deleted":true}` | 404 |

POST returns `409 Conflict` if the key already exists. Addition and update use
Redis `SET NX` and `SET XX`, respectively, so their existence checks are atomic.
PUT now updates existing keys only; use POST to add new keys.

Run these commands in order:

```sh
# Add
curl -i -X POST http://127.0.0.1:8081/cache/greeting \
  -H 'Content-Type: text/plain' --data-binary 'Hello Redis'

# Fetch
curl -i http://127.0.0.1:8081/cache/greeting

# Update
curl -i -X PUT http://127.0.0.1:8081/cache/greeting \
  -H 'Content-Type: text/plain' --data-binary 'Updated value'

# Verify directly with your existing CLI
redis-cli GET greeting

# Delete
curl -i -X DELETE http://127.0.0.1:8081/cache/greeting
```

GET returns a JSON string, for example `"Hello Redis"`. Quotes, newlines, and other
special characters are escaped by `redis-cli --json`. Empty strings are supported.
Unsupported methods return `405` with `Allow: GET, POST, PUT, DELETE`.
Invalid keys return `400`.

Keys are 1–128 ASCII letters, digits, underscores, hyphens, dots, or colons.
Keys are used directly in Redis database 0; there is no prefix or automatic expiry.
Values are text (no NUL bytes), up to 1024 bytes by default. POST and PUT require
`Content-Length`; chunked bodies and `Expect` are unsupported. curl supplies
`Content-Length` for the example above. Oversized bodies return `413`.

`cache.c` handles the cache API. `redis.c` starts one
`redis-cli` process per cache request using literal arguments, without a shell.
The executable must be on PATH or set to an absolute path in `config.h`.
The installed CLI must support `--json` and `-e` (your Redis CLI 7.2 does).
`REDISCLI_AUTH` can be set in the HTTP server environment for password authentication.
CLI failures/timeouts or oversized Redis replies return `503`. A timed-out mutation
might already have reached Redis; read the key before deciding whether to retry.
This process-per-request approach keeps linking simple, but adds overhead.

## SQLite books

The default database is `data/books.sqlite`, containing 271,379 imported rows.
Native paths are relative to the directory where you start the server, so run
from `projects/http-server`. Override the path without recompiling:

```sh
BOOKS_DB_PATH=/absolute/path/to/books.sqlite ./http-server

BOOKS_DB_PATH=~/git/dataset/data/books_data/books.sqlite ./http-server
```

The connection code is in `sqlite.c`; SQL and API field mapping are in `books.c`.
SQL uses bound parameters, including the JSON body and ISBN. JSON parsing and
serialization use SQLite JSON functions. SQLite 3.38+ is required. There is no
shell, database subprocess, or schema migration for books.

| JSON field | SQLite column |
| --- | --- |
| `isbn` | `ISBN` |
| `title` | `Book_Title` |
| `author` | `Book_Author` |
| `publication_year` | `Year_Of_Publication` |
| `publisher` | `Publisher` |
| `image_url_s`, `image_url_m`, `image_url_l` | `Image_URL_S`, `Image_URL_M`, `Image_URL_L` |

ISBN replaces the previous numeric ID. It stays a string to preserve leading
zeros and letters such as X. It accepts 1–32 ASCII letters, digits, or hyphens.
The dataset contains publication years, not full dates: `published_date` is no
longer an API field. All stored columns are TEXT, so returned years are strings.

| Method | Path | Operation |
| --- | --- | --- |
| GET | `/books` | List the first 100 rows in rowid order as a JSON array. |
| GET | `/books/0195153448` | Fetch the ISBN, or return 404. |
| GET | `/books?title=mythology` | Case-insensitive partial title search; return an array. |
| POST | `/books` | Add a book; requires a new string `isbn`; return 201 or 409. |
| PUT | `/books/0195153448` | Update supplied fields; return the book or 404. |
| DELETE | `/books/0195153448` | Delete and return the book, or 404. |

```sh
curl -i http://127.0.0.1:8081/books
curl -i http://127.0.0.1:8081/books/0195153448
```

### Search by partial title

```sh
curl -G http://127.0.0.1:8081/books --data-urlencode 'title=mythology'
curl -G http://127.0.0.1:8081/books --data-urlencode 'title=Alice in Wonderland'
```

`GET /books?title=...` returns a JSON array of up to `BOOKS_LIST_LIMIT` matches,
in rowid order. A title can match anywhere in the book name. ASCII case is ignored:
`mythology`, `MYTHOLOGY`, and `MyThOlOgY` match the same titles. SQLite's built-in
lower() does not perform full Unicode case folding, so accented/non-ASCII letter
case can still matter.

The search feature lives in `books_search.c` and uses a bound parameter. `%` and
`_` are literal characters rather than wildcard operators. Spaces may be encoded
as `%20` or `+`; curl's `--data-urlencode` handles encoding for you. Supply exactly
one nonempty `title` parameter, at most 128 decoded bytes. Invalid encoding,
embedded control characters, duplicate/unknown parameters, or empty text return
`400`. Only GET is allowed on this search route. No matches returns `200` with
`[]`. Search currently covers titles only, with no synopsis requirement or schema
change. It scans titles without adding an index.

Example mutations using a new test ISBN:

```sh
curl -i -X POST http://127.0.0.1:8081/books \
  -H 'Content-Type: application/json' \
  --data-binary '{"isbn":"TEST000001","title":"Sample Book","author":"Example Author","publication_year":2026}'

curl -i -X PUT http://127.0.0.1:8081/books/TEST000001 \
  -H 'Content-Type: application/json' --data-binary '{"title":"Updated title"}'

curl -i -X DELETE http://127.0.0.1:8081/books/TEST000001
```

Other descriptive fields are optional on POST and default to NULL. PUT preserves
omitted fields; explicit JSON null clears them. ISBN is immutable on PUT; the URL
selects it. Unknown properties are ignored. Descriptive values must be strings or
null; publication_year may also be an integer. Bodies retain the existing 1024-byte
limit and Content-Length requirement.

Writes use transactions. Adding checks ISBN existence inside a write transaction;
the original table and its data are not altered at startup. Reads do not require
Redis or PostgreSQL. Missing/unavailable database files or locks return `503`;
malformed input returns `400`; oversized JSON or other SQL failures return `502`.
Lists are capped, not paginated. No full-text search or indexes are added.

## Test status endpoints

In another terminal:

```sh
curl -i http://127.0.0.1:8081/live
curl -i http://127.0.0.1:8081/ready
curl -i http://127.0.0.1:8081/health
```

Expected status: `200 OK`. The respective response bodies are:

```json
{"live":"true"}
{"ready":"true"}
{"health":"true"}
```

These endpoints report a fixed status; they do not check dependencies or resources.
Each handler lives in its own file; `filter.c` validates and routes requests.

Other methods on these paths return `405 Method Not Allowed` with `Allow: GET`:

```sh
curl -i -X POST http://127.0.0.1:8081/live
```

Other paths return `404 Not Found`:

```sh
curl -i http://127.0.0.1:8081/missing
```

This is a small learning example: local access, sequential clients, headers up to
4095 bytes, bounded text bodies, and one request per connection. It has no TLS, concurrency, or full
HTTP protocol validation. File responsibilities are described in `Design.md`.

### Earlier manual CSV import notes

These earlier commands are retained for reference. The active books endpoint
already uses the converted and renamed `data/books.sqlite`; no import is needed.


```sh
sqlite3 /Users/zainabfirdaus/git/dataset/books_data/preprocessing/books.sqlite <<'SQL'
.mode csv
.import "/Users/zainabfirdaus/git/dataset/books_data/preprocessing/books_preprocessed.csv" books
.schema books
SELECT COUNT(*) AS total_books FROM books;
SQL

```
