#include "heartbeat.h"
#include "storage_manager.h"
#include "../common/logging.h"
#include "../common/utils.h"
#include <pthread.h>
#include <unistd.h>
#include <stdbool.h>

#define HEARTBEAT_INTERVAL 5    // Check every 5 seconds
#define HEARTBEAT_TIMEOUT 15000 // 15 seconds timeout in milliseconds

static pthread_t heartbeat_thread;
static bool monitoring_active = false;

// External access to storage server list (from storage_manager.c)
extern StorageServer* ss_list_head;
extern pthread_rwlock_t ss_lock;

void* heartbeat_monitor_thread(void* arg) {
    (void)arg;
    
    log_message(LOG_LEVEL_INFO, "Heartbeat monitor thread started");
    
    while (monitoring_active) {
        sleep(HEARTBEAT_INTERVAL);
        
        pthread_rwlock_rdlock(&ss_lock);
        StorageServer* current = ss_list_head;
        
        while (current) {
            if (current->is_active) {
                long long now = get_current_time_ms();
                long long time_since_heartbeat = now - current->last_heartbeat;
                
                if (time_since_heartbeat > HEARTBEAT_TIMEOUT) {
                    pthread_rwlock_unlock(&ss_lock);
                    
                    // Mark as inactive
                    mark_storage_server_inactive(current->id);
                    log_message(LOG_LEVEL_ERROR, 
                               "Storage Server %d marked inactive (heartbeat timeout: %lld ms)",
                               current->id, time_since_heartbeat);
                    printf("[HEARTBEAT] Storage Server %d failed (no heartbeat for %lld ms)\n",
                           current->id, time_since_heartbeat);
                    
                    pthread_rwlock_rdlock(&ss_lock);
                }
            }
            current = current->next;
        }
        
        pthread_rwlock_unlock(&ss_lock);
    }
    
    log_message(LOG_LEVEL_INFO, "Heartbeat monitor thread stopped");
    return NULL;
}

int init_heartbeat_monitor() {
    monitoring_active = false;
    log_message(LOG_LEVEL_INFO, "Heartbeat monitor initialized");
    return 0;
}

int start_heartbeat_monitor() {
    if (monitoring_active) {
        return 0; // Already running
    }
    
    monitoring_active = true;
    
    if (pthread_create(&heartbeat_thread, NULL, heartbeat_monitor_thread, NULL) != 0) {
        log_message(LOG_LEVEL_ERROR, "Failed to create heartbeat monitor thread");
        monitoring_active = false;
        return -1;
    }
    
    log_message(LOG_LEVEL_INFO, "Heartbeat monitor started");
    return 0;
}

void stop_heartbeat_monitor() {
    if (monitoring_active) {
        monitoring_active = false;
        pthread_join(heartbeat_thread, NULL);
        log_message(LOG_LEVEL_INFO, "Heartbeat monitor stopped");
    }
}

void cleanup_heartbeat_monitor() {
    stop_heartbeat_monitor();
}
