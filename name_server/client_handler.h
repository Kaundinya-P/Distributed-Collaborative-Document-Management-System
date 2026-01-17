#ifndef CLIENT_HANDLER_H
#define CLIENT_HANDLER_H

#include "../common/protocol.h"

// Client information
typedef struct ClientInfo {
    int sockfd;
    char username[MAX_USERNAME_LEN];
    char ip[16];
    uint16_t port;
} ClientInfo;

// Handle client connection
void* handle_client_connection(void* arg);

// Command handlers
int handle_view_command(ClientInfo* client, MessageHeader* header, void* data);
int handle_read_command(ClientInfo* client, FileOpMsg* msg);
int handle_create_command(ClientInfo* client, FileOpMsg* msg);
int handle_write_command(ClientInfo* client, FileOpMsg* msg);
int handle_delete_command(ClientInfo* client, FileOpMsg* msg);
int handle_info_command(ClientInfo* client, FileOpMsg* msg);
int handle_stream_command(ClientInfo* client, FileOpMsg* msg);
int handle_list_users_command(ClientInfo* client);
int handle_add_access_command(ClientInfo* client, FileOpMsg* msg);
int handle_remove_access_command(ClientInfo* client, FileOpMsg* msg);
int handle_exec_command(ClientInfo* client, FileOpMsg* msg);
int handle_undo_command(ClientInfo* client, FileOpMsg* msg);
int handle_request_access_command(ClientInfo* client, FileOpMsg* msg);
int handle_view_requests_command(ClientInfo* client);
int handle_approve_request_command(ClientInfo* client, FileOpMsg* msg);
int handle_deny_request_command(ClientInfo* client, FileOpMsg* msg);
int handle_create_folder_command(ClientInfo* client, FileOpMsg* msg);
int handle_move_file_command(ClientInfo* client, FileOpMsg* msg);
int handle_view_folder_command(ClientInfo* client, FileOpMsg* msg);

#endif // CLIENT_HANDLER_H
