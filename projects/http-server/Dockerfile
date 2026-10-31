# Build native Linux ARM64 code with --platform linux/arm64 on your M2 Mac.
FROM alpine:3.23 AS build
RUN apk add --no-cache build-base
WORKDIR /build
COPY *.c *.h compile.sh ./
# Change only the container's source copy; keep native macOS settings intact.
RUN sed -i \
      -e 's/^#define SERVER_PORT .*/#define SERVER_PORT 8081/' \
      -e 's/^#define SERVER_ADDRESS .*/#define SERVER_ADDRESS "0.0.0.0"/' \
      -e 's/^#define REDIS_HOST .*/#define REDIS_HOST "host.docker.internal"/' config.h \
    && sh compile.sh \
    && strip http-server

FROM alpine:3.23
# Redis's Alpine package supplies redis-cli; no database server is started.
RUN apk add --no-cache redis postgresql18-client \
    && adduser -D -u 10001 app
WORKDIR /app
COPY --from=build /build/http-server ./http-server
ENV PGHOST=host.docker.internal PGPORT=5432
USER app
EXPOSE 8081
ENTRYPOINT ["/app/http-server"]
