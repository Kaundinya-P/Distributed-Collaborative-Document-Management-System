#ifndef CLIENT_H
#define CLIENT_H

#include <stdint.h>

// Client configuration
typedef struct {
    char username[64];
    char nm_ip[16];
    uint16_t nm_port;
    int nm_socket;
} ClientConfig;

// Initialize client
int client_init(ClientConfig* config);

// Run client main loop
void client_run(ClientConfig* config);

// Shutdown client
void client_shutdown(ClientConfig* config);

#endif // CLIENT_H
