#ifndef NM_SERVER_H
#define NM_SERVER_H

#include <stdint.h>
#include <pthread.h>

// Initialize and run the Name Server
int nm_server_init(int port);
void nm_server_run();
void nm_server_shutdown();

// Thread handlers
void* handle_storage_server(void* arg);
void* handle_client(void* arg);

// Access to access request queue
#include "access_request.h"
AccessRequestQueue* get_access_request_queue();

#endif // NM_SERVER_H
