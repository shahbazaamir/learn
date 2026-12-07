# Build native Linux ARM64 code with --platform linux/arm64 on your M2 Mac.
FROM alpine:3.23 AS build
RUN apk add --no-cache build-base sqlite-dev
WORKDIR /build
COPY *.c *.h compile.sh ./
ARG EXTRA_SOURCE=""
# Change only the container's source copy; keep native macOS settings intact.
RUN sed -i \
      -e 's/^#define SERVER_PORT .*/#define SERVER_PORT 8081/' \
      -e 's/^#define SERVER_ADDRESS .*/#define SERVER_ADDRESS "0.0.0.0"/' \
      -e 's/^#define REDIS_HOST .*/#define REDIS_HOST "host.docker.internal"/' config.h \
    && if [ -n "$EXTRA_SOURCE" ]; then sh compile.sh "$EXTRA_SOURCE"; else sh compile.sh; fi \
    && strip http-server

FROM alpine:3.23
# Redis's Alpine package supplies redis-cli; no database server is started.
RUN apk add --no-cache redis sqlite-libs \
    && adduser -D -u 10001 app
WORKDIR /app
COPY --from=build /build/http-server ./http-server
COPY --chown=app:app data/books.sqlite ./data/books.sqlite
RUN chown app:app /app/data
ENV BOOKS_DB_PATH=/app/data/books.sqlite
USER app
EXPOSE 8081
ENTRYPOINT ["/app/http-server"]
