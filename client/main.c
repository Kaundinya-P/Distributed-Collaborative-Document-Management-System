#include "client.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../common/logging.h"

int main(int argc, char* argv[]) {
    if (argc != 3) {
        fprintf(stderr, "Usage: %s <nm_ip> <nm_port>\n", argv[0]);
        return 1;
    }

    // Set line buffering for stdin to avoid buffer consumption issues
    setvbuf(stdin, NULL, _IOLBF, 0);
    
    char* nm_ip = argv[1];
    int nm_port = atoi(argv[2]);

    // Ask for username
    char username[64];
    printf("Enter username: ");
    fflush(stdout);
    if (fgets(username, sizeof(username), stdin) == NULL) {
        fprintf(stderr, "Failed to read username\n");
        return 1;
    }
    
    // Remove newline
    username[strcspn(username, "\n")] = 0;

    // Initialize logging
    if (init_logging("logs/client.log", "CLIENT") != 0) {
        fprintf(stderr, "Failed to initialize logging\n");
        return 1;
    }

    log_message(LOG_LEVEL_INFO, "Client starting for user: %s", username);
    printf("Connecting to Name Server at %s:%d as user '%s'...\n", 
           nm_ip, nm_port, username);

    // Initialize and run the client
    ClientConfig config;
    strncpy(config.username, username, sizeof(config.username) - 1);
    strncpy(config.nm_ip, nm_ip, sizeof(config.nm_ip) - 1);
    config.nm_port = nm_port;
    
    if (client_init(&config) < 0) {
        fprintf(stderr, "Failed to initialize client\n");
        close_logging();
        return 1;
    }
    
    client_run(&config);
    client_shutdown(&config);
    
    close_logging();
    return 0;
}
