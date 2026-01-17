#ifndef ACCESS_REQUEST_H
#define ACCESS_REQUEST_H

#include <stdint.h>
#include <pthread.h>
#include "../common/protocol.h"

#define MAX_ACCESS_REQUESTS 1000

typedef struct {
    uint64_t request_id;
    char requester[64];
    char filename[256];
    char owner[64];
    AccessType requested_access;
    uint64_t timestamp;
    int status;  // 0 = pending, 1 = approved, 2 = denied
} AccessRequest;

typedef struct {
    AccessRequest requests[MAX_ACCESS_REQUESTS];
    int count;
    pthread_mutex_t lock;
    uint64_t next_id;
} AccessRequestQueue;

// Initialize access request system
int init_access_request_system(AccessRequestQueue* queue);

// Submit a new access request
uint64_t submit_access_request(AccessRequestQueue* queue, const char* requester, 
                                const char* filename, const char* owner, AccessType access_type);

// View all pending requests for a user (as file owner)
int get_pending_requests(AccessRequestQueue* queue, const char* owner, 
                         AccessRequest* results, int max_results);

// Approve an access request
int approve_access_request(AccessRequestQueue* queue, uint64_t request_id, const char* owner);

// Deny an access request
int deny_access_request(AccessRequestQueue* queue, uint64_t request_id, const char* owner);

// Get request by ID
AccessRequest* get_request_by_id(AccessRequestQueue* queue, uint64_t request_id);

// Cleanup access request system
void cleanup_access_request_system(AccessRequestQueue* queue);

#endif // ACCESS_REQUEST_H
