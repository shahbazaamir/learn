#include "http.h"
#include "config.h"
#include "logging.h"
#include <arpa/inet.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

int serve(unsigned short port)
{
    /* 
    
    1. Keep the process alive if a client disconnects while we send a reply.
    
    */
    signal(SIGPIPE, SIG_IGN);

    /* 
    
    2. Create an IPv4 TCP socket and allow reuse of the local address on restart.
    
    */
    int server = socket(AF_INET, SOCK_STREAM, 0);
    if (server < 0) { perror("socket"); return 1; }
    int reuse = 1;
    setsockopt(server, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));

    /* 
    
    3. Set the local address and convert the port to network byte order. 
    
    */
    struct sockaddr_in address = {0};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    inet_pton(AF_INET, SERVER_ADDRESS, &address.sin_addr);

    /* 
    
    4. Bind the socket and request the configured backlog of pending connections.
    
    */
    if (bind(server, (struct sockaddr *)&address, sizeof(address)) < 0 ||
        listen(server, CONNECTION_BACKLOG) < 0) {
        perror("bind/listen"); close(server); return 1;
    }
    printf("Listening on http://%s:%hu/live\n", SERVER_ADDRESS, port);
    fflush(stdout);

    /*
    
    5. Accept and serve one client at a time; retry interrupted accept calls. 
    
    */
    for (;;) {
        int client = accept(server, NULL, NULL);
        if (client < 0) {
            if (errno == EINTR) continue;
            perror("accept"); close(server); return 1;
        }

        /*
        
        6. Apply the configured timeout to blocking socket reads and writes.
        
        */
        struct timeval timeout = {SOCKET_TIMEOUT_SECONDS, 0};
        setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
        setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));

        /* 7. Read the headers and bounded body before dispatching the request. */
        logging_begin();
        char request[REQUEST_BUFFER_SIZE + CACHE_VALUE_MAX + 1];
        if (read_request(client, request)) {
            logging_request(request);
            handle_request(client, request);
        }

        /*
        
        9. Close this connection, then wait for the next client. 
        
        */
        close(client);
        logging_end();
    }
}
