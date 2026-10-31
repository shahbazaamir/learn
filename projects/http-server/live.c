#include "http.h"

void handle_live(int client)
{
    reply(client, 200, "OK", "{\"live\":\"true\"}");
}
