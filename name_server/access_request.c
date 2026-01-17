#include "access_request.h"
#include "../common/logging.h"
#include <string.h>
#include <time.h>
#include <stdlib.h>

int init_access_request_system(AccessRequestQueue* queue) {
    memset(queue, 0, sizeof(AccessRequestQueue));
    pthread_mutex_init(&queue->lock, NULL);
    queue->next_id = 1;
    
    log_message(LOG_LEVEL_INFO, "Access request system initialized");
    return 0;
}

uint64_t submit_access_request(AccessRequestQueue* queue, const char* requester, 
                                const char* filename, const char* owner, AccessType access_type) {
    pthread_mutex_lock(&queue->lock);
    
    if (queue->count >= MAX_ACCESS_REQUESTS) {
        pthread_mutex_unlock(&queue->lock);
        log_message(LOG_LEVEL_ERROR, "Access request queue is full");
        return 0;
    }
    
    // Check if there's already a pending request for this user/file combination
    for (int i = 0; i < queue->count; i++) {
        if (queue->requests[i].status == 0 &&  // pending
            strcmp(queue->requests[i].requester, requester) == 0 &&
            strcmp(queue->requests[i].filename, filename) == 0) {
            pthread_mutex_unlock(&queue->lock);
            log_message(LOG_LEVEL_WARNING, "Duplicate access request from %s for %s", requester, filename);
            return 0;  // Duplicate request
        }
    }
    
    AccessRequest* req = &queue->requests[queue->count];
    req->request_id = queue->next_id++;
    strncpy(req->requester, requester, sizeof(req->requester) - 1);
    strncpy(req->filename, filename, sizeof(req->filename) - 1);
    strncpy(req->owner, owner, sizeof(req->owner) - 1);
    req->requested_access = access_type;
    req->timestamp = time(NULL);
    req->status = 0;  // pending
    
    queue->count++;
    
    uint64_t request_id = req->request_id;
    pthread_mutex_unlock(&queue->lock);
    
    log_message(LOG_LEVEL_INFO, "Access request #%lu: %s requests %s access to '%s' (owner: %s)", 
             request_id, requester, access_type == ACCESS_READ ? "READ" : "WRITE", filename, owner);
    printf("[ACCESS REQUEST] Request #%lu: %s -> %s for '%s' (%s access)\n",
           request_id, requester, owner, filename, access_type == ACCESS_READ ? "READ" : "WRITE");
    
    return request_id;
}

int get_pending_requests(AccessRequestQueue* queue, const char* owner, 
                         AccessRequest* results, int max_results) {
    pthread_mutex_lock(&queue->lock);
    
    int count = 0;
    for (int i = 0; i < queue->count && count < max_results; i++) {
        if (queue->requests[i].status == 0 &&  // pending
            strcmp(queue->requests[i].owner, owner) == 0) {
            results[count++] = queue->requests[i];
        }
    }
    
    pthread_mutex_unlock(&queue->lock);
    
    log_message(LOG_LEVEL_INFO, "Found %d pending requests for user '%s'", count, owner);
    return count;
}

AccessRequest* get_request_by_id(AccessRequestQueue* queue, uint64_t request_id) {
    // Caller must hold lock
    for (int i = 0; i < queue->count; i++) {
        if (queue->requests[i].request_id == request_id) {
            return &queue->requests[i];
        }
    }
    return NULL;
}

int approve_access_request(AccessRequestQueue* queue, uint64_t request_id, const char* owner) {
    pthread_mutex_lock(&queue->lock);
    
    AccessRequest* req = get_request_by_id(queue, request_id);
    if (!req) {
        pthread_mutex_unlock(&queue->lock);
        log_message(LOG_LEVEL_ERROR, "Access request #%lu not found", request_id);
        return -1;
    }
    
    // Verify ownership
    if (strcmp(req->owner, owner) != 0) {
        pthread_mutex_unlock(&queue->lock);
        log_message(LOG_LEVEL_ERROR, "User '%s' is not the owner of the file in request #%lu", owner, request_id);
        return -2;
    }
    
    if (req->status != 0) {
        pthread_mutex_unlock(&queue->lock);
        log_message(LOG_LEVEL_ERROR, "Access request #%lu is not pending (status: %d)", request_id, req->status);
        return -3;
    }
    
    req->status = 1;  // approved
    
    char requester[64], filename[256];
    AccessType access_type = req->requested_access;
    strncpy(requester, req->requester, sizeof(requester) - 1);
    strncpy(filename, req->filename, sizeof(filename) - 1);
    
    pthread_mutex_unlock(&queue->lock);
    
    log_message(LOG_LEVEL_INFO, "Access request #%lu approved by %s", request_id, owner);
    printf("[ACCESS APPROVED] Request #%lu: %s granted %s access to '%s'\n",
           request_id, requester, access_type == ACCESS_READ ? "READ" : "WRITE", filename);
    
    return 0;
}

int deny_access_request(AccessRequestQueue* queue, uint64_t request_id, const char* owner) {
    pthread_mutex_lock(&queue->lock);
    
    AccessRequest* req = get_request_by_id(queue, request_id);
    if (!req) {
        pthread_mutex_unlock(&queue->lock);
        log_message(LOG_LEVEL_ERROR, "Access request #%lu not found", request_id);
        return -1;
    }
    
    // Verify ownership
    if (strcmp(req->owner, owner) != 0) {
        pthread_mutex_unlock(&queue->lock);
        log_message(LOG_LEVEL_ERROR, "User '%s' is not the owner of the file in request #%lu", owner, request_id);
        return -2;
    }
    
    if (req->status != 0) {
        pthread_mutex_unlock(&queue->lock);
        log_message(LOG_LEVEL_ERROR, "Access request #%lu is not pending (status: %d)", request_id, req->status);
        return -3;
    }
    
    req->status = 2;  // denied
    
    char requester[64], filename[256];
    AccessType access_type = req->requested_access;
    strncpy(requester, req->requester, sizeof(requester) - 1);
    strncpy(filename, req->filename, sizeof(filename) - 1);
    
    pthread_mutex_unlock(&queue->lock);
    
    log_message(LOG_LEVEL_INFO, "Access request #%lu denied by %s", request_id, owner);
    printf("[ACCESS DENIED] Request #%lu: %s denied %s access to '%s'\n",
           request_id, requester, access_type == ACCESS_READ ? "READ" : "WRITE", filename);
    
    return 0;
}

void cleanup_access_request_system(AccessRequestQueue* queue) {
    pthread_mutex_destroy(&queue->lock);
    log_message(LOG_LEVEL_INFO, "Access request system cleaned up");
}
