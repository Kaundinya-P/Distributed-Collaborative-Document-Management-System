#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "nm_server.h"
#include "../common/logging.h"

int main(int argc, char* argv[]) {
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <port>\n", argv[0]);
        return 1;
    }

    int port = atoi(argv[1]);
    if (port <= 0 || port > 65535) {
        fprintf(stderr, "Invalid port number\n");
        return 1;
    }

    // Initialize logging
    if (init_logging("logs/name_server.log", "NAME_SERVER") != 0) {
        fprintf(stderr, "Failed to initialize logging\n");
        return 1;
    }

    log_message(LOG_LEVEL_INFO, "Starting Name Server on port %d", port);
    printf("Name Server starting on port %d...\n", port);

    // Initialize and run the name server
    if (nm_server_init(port) < 0) {
        fprintf(stderr, "Failed to initialize Name Server\n");
        close_logging();
        return 1;
    }
    
    nm_server_run();
    nm_server_shutdown();

    close_logging();
    return 0;
}
