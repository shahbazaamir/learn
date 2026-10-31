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

1. `main.c` starts the server; `config.h` defines HTTP, Redis, and PostgreSQL settings.
2. `server.c` accepts connections; `request.c` reads bounded headers and request bodies, requiring a length for POST and PUT.
3. `filter.c` routes to separate live, ready, health, and cache handlers; `cache.c` and `books.c` provide their respective CRUD APIs.
4. `redis.c` invokes `redis-cli`; `postgres.c` invokes `psql`. Both use existing tools without a shell; books SQL quotes input through psql variables.
5. `response.c` sends JSON responses; clients run sequentially with bounded socket and backend subprocess waits.


### Errors and limits

- Request buffers are bounded. Oversized headers return `431`; oversized bodies return `413`.
- Invalid requests or cache keys return `400`; POST and PUT without `Content-Length` return `411`.
- Missing routes or keys return `404`; unsupported methods return `405`; adding an existing key returns `409`.
- Redis CLI failures, command errors, timeouts, or oversized replies return `503`; unexpected reply types return `502`.
- PostgreSQL JSON/conversion/constraint errors return `400`, unique conflicts `409`, backend failures/timeouts `503`, and other database failures or oversized output `502`.
- A timed-out mutation may have reached Redis or committed in PostgreSQL. Fetch the key or book before retrying.
- Request and JSON buffers use stack memory. Increasing their configured sizes increases stack usage.
- Client sockets and subprocess pipes are closed, and child processes are reaped. These cleanup paths do not imply that all memory or resource errors have been ruled out.

### Configure

Constants in `config.h` are build-time settings: edit, recompile with `sh compile.sh`,
then restart `./http-server`. API routes and methods are defined in code, not in
`config.h`. Environment settings must be present when the server starts.

| What to configure | Where | Current value | Effect |
| --- | --- | --- | --- |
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
| PostgreSQL executable | `config.h`: `POSTGRES_CLI` | `psql` | Existing executable found on PATH, or an absolute path. No libpq linking is required. |
| PostgreSQL host/port/database/user | Server environment: `PGHOST`, `PGPORT`, `PGDATABASE`, `PGUSER` | Existing psql defaults unless supplied | Passed through the environment; each books request opens its own connection. |
| PostgreSQL password | Existing `.pgpass` / `PGPASSFILE` | External configuration | psql never prompts; no credentials are stored in source. |
| PostgreSQL timeout | `config.h`: `POSTGRES_TIMEOUT_MS` | `3000` milliseconds | Bounds subprocess wait and sets SQL statement_timeout; child defaults PGCONNECT_TIMEOUT to 2 seconds unless already set. |
| PostgreSQL response buffer | `config.h`: `POSTGRES_JSON_SIZE` | `65536` bytes | Limits captured response JSON; oversized output returns 502. |
| Books list limit | `config.h`: `BOOKS_LIST_LIMIT` | `100` rows | Caps GET /books results, ordered by ID. |
| Books API/table | `filter.c`; `books.c` | Existing `books` table | GET /books lists; POST adds; GET, PUT, DELETE /books/<id> operate on numeric IDs. No schema changes. |
| Storage persistence | External Redis server configuration | Not controlled by this project | Redis settings determine whether values survive a Redis restart; the HTTP server does not write cache data to local files. |

POST and PUT require `Content-Length`. Chunked requests are rejected; `Expect`
headers return `417`. The server uses one request per connection and closes it
after the response. HTTP authentication and TLS are not implemented.
