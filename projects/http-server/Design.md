### Guidelines

- Avoid libraries that make the binary bulky
- Minimalistic approach
- Procedural 
- No unused files 
- Small files 
- Compact and readable code
- New files for new features; related cache operations share `cache.c`
- Preserve existing implementation and API contracts unless a change is requested
- Support ARM RISC systems through portable C and POSIX APIs

### Structure

1. `main.c` starts the server; `config.h` defines HTTP, Redis, and SQLite books settings.
2. `server.c` accepts connections; `request.c` reads bounded headers and request bodies, requiring a length for POST and PUT.
3. `filter.c` routes to separate live, ready, health, and cache handlers; `cache.c` and `books.c` provide their respective CRUD APIs; `books_search.c` handles title queries.
4. `redis.c` invokes `redis-cli` without a shell; `sqlite.c` opens the books file through SQLite C APIs with bound SQL parameters. The older PostgreSQL adapter is retained but not linked.
5. `response.c` sends JSON responses; clients run sequentially with bounded socket and backend subprocess waits. Shared logging hooks are silent by default; linking `logging.c` enables HTTP access logs and SQLite diagnostics.


### Errors and limits

- Request buffers are bounded. Oversized headers return `431`; oversized bodies return `413`.
- Invalid requests or cache keys return `400`; POST and PUT without `Content-Length` return `411`.
- Missing routes or keys return `404`; unsupported methods return `405`; adding an existing key returns `409`.
- Redis CLI failures, command errors, timeouts, or oversized replies return `503`; unexpected reply types return `502`.
- Books input validation errors return `400`, duplicate ISBNs `409`, unavailable database files or locks `503`, and other SQLite failures or oversized output `502`.
- A timed-out mutation may have reached Redis or committed in SQLite. Fetch the key or book before retrying.
- Request and JSON buffers use stack memory. Increasing their configured sizes increases stack usage.
- Client sockets and subprocess pipes are closed, and child processes are reaped. These cleanup paths do not imply that all memory or resource errors have been ruled out.

### Configure

Constants in `config.h` are build-time settings: edit, recompile with `sh compile.sh`,
then restart `./http-server`. API routes and methods are defined in code, not in
`config.h`. Environment settings must be present when the server starts.

| What to configure | Where | Current value | Effect |
| --- | --- | --- | --- |
| Optional logging | `sh compile.sh logging.c`; Docker build argument `EXTRA_SOURCE=logging.c` | Omitted in normal builds | Enables shared request/response and SQLite error logging to stderr without adding log statements to API handlers. |
| HTTP port | `config.h`: `SERVER_PORT` | `8081` | Port passed to `serve()` by `main.c`. |
| HTTP bind address | `config.h`: `SERVER_ADDRESS` | `127.0.0.1` | IPv4 address on which the server listens; currently local access only. |
| Connection backlog | `config.h`: `CONNECTION_BACKLOG` | `16` | Requested pending-connection queue size; clients are still served sequentially. |
| Socket timeout | `config.h`: `SOCKET_TIMEOUT_SECONDS` | `5` seconds | Blocking read/write timeout per socket call, not a total request deadline. |
| Header buffer | `config.h`: `REQUEST_BUFFER_SIZE` | `4096` bytes | Reserves one byte for NUL, allowing at most 4095 bytes through the end of the headers. |
| Cache value/body limit | `config.h`: `CACHE_VALUE_MAX` | `1024` bytes | Maximum incoming body size; values are text without NUL bytes. Empty values are allowed. |
| Cache reply buffer | `config.h`: `CACHE_JSON_SIZE` | `CACHE_VALUE_MAX * 6 + 32` = `6176` bytes | Space for the Redis CLI JSON reply, including escaping and termination. |
| Redis executable | `config.h`: `REDIS_CLI` | `redis-cli` | Executable found through PATH; can be replaced with an absolute path. Must support `--json` and `-e`. |
| Redis host | `config.h`: `REDIS_HOST` | `127.0.0.1` | Host passed to `redis-cli -h`. |
| Redis port | `config.h`: `REDIS_PORT` | `6379` | Port passed to `redis-cli -p`. |
| Redis subprocess timeout | `config.h`: `REDIS_TIMEOUT_MS` | `2000` milliseconds | Deadline for collecting the CLI reply and waiting for the child process. |
| Redis password | Server environment: `REDISCLI_AUTH` | Unset unless supplied externally | Inherited by the CLI for password authentication; no password is stored in source. |
| Redis database index | `redis.c`: CLI arguments | `0` (CLI default) | No index constant exists. Selecting another index requires adding `-n` and its value to the CLI arguments. |
| Cache key format | `cache.c`: validation | 1–128 ASCII letters, digits, `_`, `-`, `.`, `:` | Keys map directly to Redis keys; no URL decoding, query parameters, or prefix. |
| Cache expiry | `cache.c` / `redis.c`: SET options | No expiry option | New keys have no TTL; updating via SET XX clears any existing TTL. |
| Status APIs | `filter.c`; `live.c`, `ready.c`, `health.c` | GET `/live`, `/ready`, `/health` | Return fixed JSON status; do not check Redis or other dependencies. |
| Cache API | `filter.c`; `cache.c` | `/cache/<key>` | GET fetches, POST adds, PUT updates, DELETE removes. POST uses SET NX; PUT uses SET XX. |
| Books database | `config.h`: `BOOKS_DB_FILE`; runtime `BOOKS_DB_PATH` | `data/books.sqlite` natively | Uses the existing file; missing files are not created. Docker sets the path to `/app/data/books.sqlite`. |
| SQLite busy timeout | `config.h`: `SQLITE_BUSY_TIMEOUT_MS` | `2000` milliseconds | Bounds waiting for database locks; not a total SQL execution deadline. |
| Books response buffer | `config.h`: `BOOKS_JSON_SIZE` | `65536` bytes | Maximum captured JSON result, including termination. |
| Books list limit | `config.h`: `BOOKS_LIST_LIMIT` | `100` rows | Caps GET /books results in rowid order. |
| Books API/table | `filter.c`; `books.c` | Existing `books` table | GET /books lists; POST adds; GET, PUT, DELETE /books/<isbn> use string ISBNs. Fields map to imported column names; publication_year replaces published_date. No startup schema changes. |
| Books title search | `filter.c`; `books_search.c` | GET `/books?title=...` | Literal substring matching with ASCII case folding; one URL-decoded title up to 128 bytes; results capped by BOOKS_LIST_LIMIT. |
| Storage persistence | SQLite file / Docker books-data volume; external Redis settings | File-backed books, external Redis cache | Books writes persist in SQLite; Redis persistence is managed separately. A Docker named volume retains book edits when containers are replaced. |

POST and PUT require `Content-Length`. Chunked requests are rejected; `Expect`
headers return `417`. The server uses one request per connection and closes it
after the response. HTTP authentication and TLS are not implemented.
