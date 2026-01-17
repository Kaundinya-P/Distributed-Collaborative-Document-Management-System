#ifndef STORAGE_MANAGER_H
#define STORAGE_MANAGER_H

#include <stdbool.h>
#include <stdint.h>

// Storage Server information
typedef struct StorageServer {
    int id;
    int sockfd;  // Socket connection to SS
    char ip[16];
    uint16_t nm_port;
    uint16_t client_port;
    bool is_active;
    long long last_heartbeat;
    struct StorageServer* next;
} StorageServer;

// Initialize storage manager
int storage_manager_init();

// Register a storage server
int register_storage_server(int sockfd, const char* ip, uint16_t nm_port, 
                            uint16_t client_port, int requested_id);

// Get storage server by ID
StorageServer* get_storage_server(int id);

// Get any available storage server
StorageServer* get_available_storage_server();

// Mark storage server as inactive
int mark_storage_server_inactive(int id);

// Update heartbeat
int update_storage_server_heartbeat(int id);

// Get count of active storage servers
int get_active_ss_count();

// Get replica storage servers (different from primary)
int get_replica_servers(int primary_ss_id, StorageServer** replicas, int max_replicas);

// Cleanup
void storage_manager_cleanup();

#endif // STORAGE_MANAGER_H
