#include "http.h"

void handle_health(int client)
{
    reply(client, 200, "OK", "{\"health\":\"true\"}");
}
