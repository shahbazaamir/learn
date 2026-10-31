# Minimal C HTTP server

GET `/live`, `/ready`, and `/health` return status JSON.
The `/cache/<key>` API fetches, adds, updates, and deletes Redis strings.
The `/books` API operates on the existing PostgreSQL `books` table.
Requires a C compiler on macOS or Linux, the existing `redis-cli` executable,
and a running Redis server for cache operations. Books operations use the existing
`psql` executable and a PostgreSQL server. No C client library or additional
installation is needed.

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
backlog in `config.h`. Redis host, port, CLI executable, subprocess timeout,
and maximum cache value size are configured there too. Recompile and restart after changing these constants.
The header is included by the C files; do not compile it separately.

## Docker on Mac M2 (Apple Silicon)

These instructions target Docker Desktop running Linux ARM64 containers on your
M2 Mac. Redis and PostgreSQL remain on macOS; only the HTTP application and its
CLI clients run in the container. No software is installed on macOS by these steps.

The multi-stage `Dockerfile` compiles the C sources inside Alpine Linux 3.23,
then copies the stripped executable into a separate runtime image. The runtime
includes `redis-cli` (from Alpine's `redis` package) and `postgresql18-client`.
It runs as a non-root user; neither database server is started in this container.
The macOS executable is excluded by `.dockerignore`.

Build from this directory:

```sh
cd /Users/zainabfirdaus/git/learn/projects/http-server
docker build --platform linux/arm64 -t c-http-server:m2 .
```

The first build downloads Alpine images and packages into Docker. The container's
copy of `config.h` uses port `8081`, HTTP bind address `0.0.0.0`, and Redis host
`host.docker.internal`. Your checked-in `config.h` and native build are unchanged.
The Redis port still comes from `REDIS_PORT` in `config.h`.

Docker Desktop provides `host.docker.internal` for reaching services on your Mac.
[Docker Desktop networking documentation](https://docs.docker.com/desktop/features/networking/networking-how-tos/)

Start the container, replacing the PostgreSQL placeholders:

```sh
docker run --rm --init --platform linux/arm64 --name c-http-server \
  -p 127.0.0.1:8081:8081 \
  -e PGDATABASE=your_database \
  -e PGUSER=your_user \
  -e PGPASSWORD -e REDISCLI_AUTH \
  c-http-server:m2
```

`PGHOST` defaults to `host.docker.internal` and `PGPORT` to `5432` in the image.
Override them with `-e PGHOST=... -e PGPORT=...` if necessary. The existing `books`
table must be in that database. Ensure the Mac services accept connections from
Docker Desktop; PostgreSQL's listener and authentication rules must allow it.

The `-e PGPASSWORD` and `-e REDISCLI_AUTH` options forward those variables from
your terminal if set. Set them before running only if the respective service
requires a password. Your Mac's `.pgpass` is not automatically copied into the
container. Do not put credentials in the Dockerfile or image.

Test from another Mac terminal:

```sh
curl -i http://127.0.0.1:8081/live
curl -i http://127.0.0.1:8081/books

curl -i -X POST http://127.0.0.1:8081/cache/docker-example \
  --data-binary 'Hello from Docker'
curl -i http://127.0.0.1:8081/cache/docker-example
curl -i -X DELETE http://127.0.0.1:8081/cache/docker-example
```

`/live` returns `{"live":"true"}` even if databases are unavailable. To check
backend connections directly, while the container runs:

```sh
docker exec c-http-server redis-cli -h host.docker.internal -p 6379 PING
docker exec c-http-server psql -X -w -c 'SELECT id, author, published_date, title FROM books LIMIT 1;'
```

Use your configured Redis port instead of 6379 if different. If port 8081 is
already used by your native server, stop it or publish `127.0.0.1:8082:8081` and
use port 8082 in the curl commands. Rebuild the image after changing C sources or
build-time configuration, then stop and start the container again.

Inspect resources and stop the container:

```sh
docker stats c-http-server
docker stop c-http-server
```

To apply optional test limits, add `--memory=128m --cpus=0.5` to `docker run`.
These are limits, not measured usage. Docker Desktop's Linux VM also consumes
resources beyond this individual container. Your database data stays with the
external services when this disposable HTTP container is removed.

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

## PostgreSQL books

`postgres.c` runs the existing `psql` without a shell. `books.c` contains the books
API and fixed SQL templates. Request values are passed as psql variables and
quoted with `:'id'` / `:'body'`, rather than concatenated into SQL. PostgreSQL
parses request JSON and generates response JSON. See the
[psql documentation](https://www.postgresql.org/docs/current/app-psql.html).

The existing table must be available as `books` in the connection's search path:

```text
id | author | published_date | title
```

This implementation assumes an integer/bigint ID that uniquely identifies each
book, text author/title, and a date-compatible published_date. POST supplies the
ID explicitly; it does not assume a sequence or create/alter the table. If your
ID uses GENERATED ALWAYS, adjust the insert policy before using POST.

Configure your connection when starting the HTTP server (replace placeholders):

```sh
PGHOST=127.0.0.1 PGPORT=5432 PGDATABASE=your_database PGUSER=your_user ./http-server
```

Existing PostgreSQL defaults apply to variables you leave unset. Use your existing
`.pgpass`/`PGPASSFILE` for password authentication. The child uses `psql -w`, so it
never prompts for a password. Check the same connection manually with `psql`.
Do not put credentials in C source. `config.h` controls the psql executable,
subprocess/statement timeout, JSON response buffer, and list limit.

| Method | Path | Operation |
| --- | --- | --- |
| GET | `/books` | List up to 100 books, ordered by ID; return a JSON array. |
| GET | `/books/123` | Fetch a book; return its JSON object or 404. |
| POST | `/books` | Insert a book with an explicit ID; return 201 and its JSON object. |
| PUT | `/books/123` | Replace author, published_date, and title; return the updated object or 404. |
| DELETE | `/books/123` | Delete a book; return the deleted object or 404. |

Examples (use an unused ID before trying the mutation examples):

```sh
curl -i http://127.0.0.1:8081/books
curl -i http://127.0.0.1:8081/books/123

curl -i -X POST http://127.0.0.1:8081/books \
  -H 'Content-Type: application/json' \
  --data-binary '{"id":123,"author":"Jane Austen","published_date":"1813-01-28","title":"Pride and Prejudice"}'

curl -i -X PUT http://127.0.0.1:8081/books/123 \
  -H 'Content-Type: application/json' \
  --data-binary '{"author":"Jane Austen","published_date":"1813-01-28","title":"Updated title"}'

curl -i -X DELETE http://127.0.0.1:8081/books/123
```

POST and PUT take JSON objects within the existing 1024-byte HTTP body limit.
Supply all three descriptive fields on PUT: omitted fields become SQL NULL,
subject to your table constraints. An ID in a PUT body is ignored; the URL ID
selects the row. Unknown JSON properties are ignored. Responses contain only the
four columns above. Dates are returned as JSON strings; SQL NULL becomes JSON null.

Invalid JSON, field conversions, and constraint violations return `400`; unique
conflicts return `409`. Missing books return `404`, unsupported methods `405`,
connection/process failures or timeouts `503`, and other database failures or
responses above the 64 KiB buffer `502`. List results are capped, not paginated.
A failed/timed-out mutation may have committed: fetch the book before retrying.
Status and cache endpoints do not require a PostgreSQL connection.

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
