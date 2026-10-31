#include "http.h"

void handle_ready(int client)
{
    reply(client, 200, "OK", "{\"ready\":\"true\"}");
}
