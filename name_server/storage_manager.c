#include "storage_manager.h"
#include "../common/logging.h"
#include "../common/utils.h"
#include <stdlib.h>
#include <string.h>
#include <pthread.h>

// Hash table for O(1) storage server lookup
#define SS_HASH_TABLE_SIZE 100

StorageServer* ss_list_head = NULL;  // Made global for heartbeat monitoring
pthread_rwlock_t ss_lock = PTHREAD_RWLOCK_INITIALIZER;  // Made global
static StorageServer* ss_hash_table[SS_HASH_TABLE_SIZE];  // Hash table for fast lookup by ID
static int next_ss_id = 1;

// Hash function for storage server ID
static int ss_hash(int id) {
    return id % SS_HASH_TABLE_SIZE;
}

int storage_manager_init() {
    // Initialize hash table
    for (int i = 0; i < SS_HASH_TABLE_SIZE; i++) {
        ss_hash_table[i] = NULL;
    }
    log_message(LOG_LEVEL_INFO, "Storage manager initialized with hash table");
    return 0;
}

int register_storage_server(int sockfd, const char* ip, uint16_t nm_port,
                           uint16_t client_port, int requested_id) {
    if (!ip || sockfd < 0) return -1;
    
    pthread_rwlock_wrlock(&ss_lock);
    
    // Check if ID is already in use
    StorageServer* existing = ss_list_head;
    while (existing) {
        if (existing->id == requested_id && existing->is_active) {
            pthread_rwlock_unlock(&ss_lock);
            log_message(LOG_LEVEL_ERROR, "Storage server ID %d already in use", requested_id);
            return -1;
        }
        existing = existing->next;
    }
    
    // Create new storage server with requested ID
    StorageServer* ss = (StorageServer*)malloc(sizeof(StorageServer));
    ss->id = requested_id;  // Use the requested ID instead of auto-incrementing
    ss->sockfd = sockfd;  // Store the socket connection
    strncpy(ss->ip, ip, 15);
    ss->nm_port = nm_port;
    ss->client_port = client_port;
    ss->is_active = true;
    ss->last_heartbeat = get_current_time_ms();
    ss->next = ss_list_head;
    ss_list_head = ss;
    
    // Add to hash table for O(1) lookup
    int hash_index = ss_hash(ss->id);
    ss_hash_table[hash_index] = ss;
    
    // Update next_ss_id if needed (for tracking highest ID)
    if (requested_id >= next_ss_id) {
        next_ss_id = requested_id + 1;
    }
    
    pthread_rwlock_unlock(&ss_lock);
    
    log_message(LOG_LEVEL_INFO, "Registered storage server %d at %s:%u (client port: %u) [hash index: %d]",
               ss->id, ip, nm_port, client_port, hash_index);
    return ss->id;
}

StorageServer* get_storage_server(int id) {
    pthread_rwlock_rdlock(&ss_lock);
    
    // O(1) hash table lookup
    int hash_index = ss_hash(id);
    StorageServer* ss = ss_hash_table[hash_index];
    
    // Verify it's the correct ID (in case of hash collision) and is active
    if (ss && ss->id == id && ss->is_active) {
        pthread_rwlock_unlock(&ss_lock);
        return ss;
    }
    
    // If hash collision or not found, fall back to linear search (rare case)
    StorageServer* current = ss_list_head;
    while (current) {
        if (current->id == id && current->is_active) {
            pthread_rwlock_unlock(&ss_lock);
            log_message(LOG_LEVEL_DEBUG, "Storage server %d found via fallback search", id);
            return current;
        }
        current = current->next;
    }
    
    pthread_rwlock_unlock(&ss_lock);
    return NULL;
}

StorageServer* get_available_storage_server() {
    pthread_rwlock_rdlock(&ss_lock);
    
    StorageServer* current = ss_list_head;
    while (current) {
        // Check if active AND has valid socket
        if (current->is_active && current->sockfd >= 0) {
            pthread_rwlock_unlock(&ss_lock);
            return current;
        }
        current = current->next;
    }
    
    pthread_rwlock_unlock(&ss_lock);
    return NULL;
}

int mark_storage_server_inactive(int id) {
    pthread_rwlock_wrlock(&ss_lock);
    
    StorageServer* current = ss_list_head;
    while (current) {
        if (current->id == id) {
            current->is_active = false;
            // Invalidate the socket so it won't be reused
            if (current->sockfd >= 0) {
                current->sockfd = -1;
            }
            pthread_rwlock_unlock(&ss_lock);
            log_message(LOG_LEVEL_WARNING, "Marked storage server %d as inactive", id);
            return 0;
        }
        current = current->next;
    }
    
    pthread_rwlock_unlock(&ss_lock);
    return -1;
}

int update_storage_server_heartbeat(int id) {
    pthread_rwlock_wrlock(&ss_lock);
    
    StorageServer* current = ss_list_head;
    while (current) {
        if (current->id == id) {
            current->last_heartbeat = get_current_time_ms();
            pthread_rwlock_unlock(&ss_lock);
            return 0;
        }
        current = current->next;
    }
    
    pthread_rwlock_unlock(&ss_lock);
    return -1;
}

int get_active_ss_count() {
    int count = 0;
    pthread_rwlock_rdlock(&ss_lock);
    
    StorageServer* current = ss_list_head;
    while (current) {
        if (current->is_active) {
            count++;
        }
        current = current->next;
    }
    
    pthread_rwlock_unlock(&ss_lock);
    return count;
}

int get_replica_servers(int primary_ss_id, StorageServer** replicas, int max_replicas) {
    int count = 0;
    pthread_rwlock_rdlock(&ss_lock);
    
    StorageServer* current = ss_list_head;
    while (current && count < max_replicas) {
        // Find different SS that is active
        if (current->id != primary_ss_id && current->is_active) {
            replicas[count++] = current;
        }
        current = current->next;
    }
    
    pthread_rwlock_unlock(&ss_lock);
    return count;
}

void storage_manager_cleanup() {
    pthread_rwlock_wrlock(&ss_lock);
    
    StorageServer* current = ss_list_head;
    while (current) {
        StorageServer* next = current->next;
        free(current);
        current = next;
    }
    ss_list_head = NULL;
    
    // Clear hash table
    for (int i = 0; i < SS_HASH_TABLE_SIZE; i++) {
        ss_hash_table[i] = NULL;
    }
    
    pthread_rwlock_unlock(&ss_lock);
    pthread_rwlock_destroy(&ss_lock);
    log_message(LOG_LEVEL_INFO, "Storage manager cleaned up");
}
