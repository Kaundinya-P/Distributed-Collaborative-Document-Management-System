#include "ss_server.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../common/logging.h"

int main(int argc, char* argv[]) {
    if (argc != 4) {
        fprintf(stderr, "Usage: %s <nm_ip> <nm_port> <ss_id>\n", argv[0]);
        return 1;
    }

    char* nm_ip = argv[1];
    int nm_port = atoi(argv[2]);
    int ss_id = atoi(argv[3]);

    // Initialize logging
    char log_file[256];
    snprintf(log_file, sizeof(log_file), "logs/storage_server_%d.log", ss_id);
    
    if (init_logging(log_file, "STORAGE_SERVER") != 0) {
        fprintf(stderr, "Failed to initialize logging\n");
        return 1;
    }

    log_message(LOG_LEVEL_INFO, "Starting Storage Server %d", ss_id);
    printf("Storage Server %d connecting to Name Server at %s:%d...\n", 
           ss_id, nm_ip, nm_port);

    // Initialize and run the storage server
    SSConfig config;
    config.id = ss_id;
    strncpy(config.nm_ip, nm_ip, sizeof(config.nm_ip) - 1);
    config.nm_port = nm_port + 1; // NM listens on port+1 for SS
    config.client_port = 9000 + ss_id; // Dynamic client port
    snprintf(config.data_dir, sizeof(config.data_dir), 
             "data/storage_servers/ss%d", ss_id);
    
    if (ss_server_init(&config) < 0) {
        fprintf(stderr, "Failed to initialize Storage Server\n");
        close_logging();
        return 1;
    }
    
    if (register_with_nm(&config) < 0) {
        fprintf(stderr, "Failed to register with Name Server\n");
        ss_server_shutdown();
        close_logging();
        return 1;
    }
    
    ss_server_run();
    ss_server_shutdown();
    
    close_logging();
    return 0;
}
