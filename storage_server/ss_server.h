#ifndef SS_SERVER_H
#define SS_SERVER_H

#include <stdint.h>
#include <stdbool.h>

// Storage Server configuration
typedef struct {
    int id;
    char nm_ip[16];
    uint16_t nm_port;
    uint16_t client_port;
    char data_dir[256];
} SSConfig;

// Initialize Storage Server
int ss_server_init(SSConfig* config);

// Register with Name Server
int register_with_nm(SSConfig* config);

// Run Storage Server
void ss_server_run();

// Shutdown Storage Server
void ss_server_shutdown();

// Handle client connection
void* handle_ss_client(void* arg);

// Handle Name Server commands
void* handle_nm_commands(void* arg);

#endif // SS_SERVER_H
