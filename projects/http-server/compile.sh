#!/bin/sh
set -eu
cd "$(dirname "$0")"
cc -std=c11 -Wall -Wextra -Werror main.c server.c request.c filter.c \
    live.c ready.c health.c cache.c redis.c books.c books_search.c sqlite.c response.c logging_hooks.c "$@" -lsqlite3 -o http-server
