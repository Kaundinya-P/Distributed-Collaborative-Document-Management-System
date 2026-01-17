#include "client_handler.h"
#include "file_manager.h"
#include "storage_manager.h"
#include "access_control.h"
#include "access_request.h"
#include "nm_server.h"
#include "../common/network.h"
#include "../common/logging.h"
#include "../common/errors.h"
#include "../common/utils.h"
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/stat.h>

// Connected users list
static char connected_users[100][MAX_USERNAME_LEN];
static int connected_user_count = 0;
static pthread_mutex_t user_list_mutex = PTHREAD_MUTEX_INITIALIZER;

static void add_connected_user(const char* username) {
    pthread_mutex_lock(&user_list_mutex);
    // Check if already exists (shouldn't happen with unique connections but good to be safe)
    for (int i = 0; i < connected_user_count; i++) {
        if (strcmp(connected_users[i], username) == 0) {
            pthread_mutex_unlock(&user_list_mutex);
            return;
        }
    }
    
    if (connected_user_count < 100) {
        strncpy(connected_users[connected_user_count], username, MAX_USERNAME_LEN - 1);
        connected_users[connected_user_count][MAX_USERNAME_LEN - 1] = '\0';
        connected_user_count++;
    }
    pthread_mutex_unlock(&user_list_mutex);
}

static void remove_connected_user(const char* username) {
    pthread_mutex_lock(&user_list_mutex);
    for (int i = 0; i < connected_user_count; i++) {
        if (strcmp(connected_users[i], username) == 0) {
            // Move last element to this position
            if (i != connected_user_count - 1) {
                strcpy(connected_users[i], connected_users[connected_user_count - 1]);
            }
            connected_user_count--;
            break;
        }
    }
    pthread_mutex_unlock(&user_list_mutex);
}

void* handle_client_connection(void* arg) {
    ClientInfo* client = (ClientInfo*)arg;
    
    log_message(LOG_LEVEL_INFO, "Handling client %s from %s:%u", 
                client->username, client->ip, client->port);
    
    // Add to connected users
    add_connected_user(client->username);
    
    // Main client request loop
    while (1) {
        MessageHeader header;
        char buffer[8192];  // Large enough for FileOpMsg
        
        if (receive_message(client->sockfd, &header, buffer, sizeof(buffer)) < 0) {
            log_message(LOG_LEVEL_INFO, "Client %s disconnected", client->username);
            break;
        }
        
        log_request(client->ip, client->port, client->username, 
                   "Request", "Received");
        
        int result = 0;
        FileOpMsg* msg;
        
        switch (header.type) {
            case MSG_VIEW_FILES:
                result = handle_view_command(client, &header, buffer);
                break;
            case MSG_READ_FILE:
                msg = (FileOpMsg*)buffer;
                result = handle_read_command(client, msg);
                break;
            case MSG_CREATE_FILE:
                msg = (FileOpMsg*)buffer;
                result = handle_create_command(client, msg);
                break;
            case MSG_WRITE_FILE:
                msg = (FileOpMsg*)buffer;
                result = handle_write_command(client, msg);
                break;
            case MSG_DELETE_FILE:
                msg = (FileOpMsg*)buffer;
                result = handle_delete_command(client, msg);
                break;
            case MSG_INFO_FILE:
                msg = (FileOpMsg*)buffer;
                result = handle_info_command(client, msg);
                break;
            case MSG_STREAM_FILE:
                msg = (FileOpMsg*)buffer;
                result = handle_stream_command(client, msg);
                break;
            case MSG_LIST_USERS:
                result = handle_list_users_command(client);
                break;
            case MSG_ADD_ACCESS:
                msg = (FileOpMsg*)buffer;
                result = handle_add_access_command(client, msg);
                break;
            case MSG_REMOVE_ACCESS:
                msg = (FileOpMsg*)buffer;
                result = handle_remove_access_command(client, msg);
                break;
            case MSG_EXEC_FILE:
                msg = (FileOpMsg*)buffer;
                result = handle_exec_command(client, msg);
                break;
            case MSG_UNDO_FILE:
                msg = (FileOpMsg*)buffer;
                result = handle_undo_command(client, msg);
                break;
            case MSG_REQUEST_ACCESS:
                msg = (FileOpMsg*)buffer;
                result = handle_request_access_command(client, msg);
                break;
            case MSG_VIEW_REQUESTS:
                result = handle_view_requests_command(client);
                break;
            case MSG_APPROVE_REQUEST:
                msg = (FileOpMsg*)buffer;
                result = handle_approve_request_command(client, msg);
                break;
            case MSG_DENY_REQUEST:
                msg = (FileOpMsg*)buffer;
                result = handle_deny_request_command(client, msg);
                break;
            case MSG_CREATE_FOLDER:
                msg = (FileOpMsg*)buffer;
                result = handle_create_folder_command(client, msg);
                break;
            case MSG_MOVE_FILE:
                msg = (FileOpMsg*)buffer;
                result = handle_move_file_command(client, msg);
                break;
            case MSG_VIEW_FOLDER:
                msg = (FileOpMsg*)buffer;
                result = handle_view_folder_command(client, msg);
                break;
            default:
                send_error(client->sockfd, ERR_INVALID_COMMAND);
                break;
        }
    }
    
    // Remove from connected users
    remove_connected_user(client->username);
    
    close_socket(client->sockfd);
    free(client);
    return NULL;
}

int handle_read_command(ClientInfo* client, FileOpMsg* msg) {
    FileMetadata* metadata = find_file(msg->filename);
    
    if (!metadata) {
        log_message(LOG_LEVEL_WARNING, "READ failed: file %s not found (user: %s)", 
                   msg->filename, client->username);
        printf("[READ] Failed: file '%s' not found (user: %s)\n", msg->filename, client->username);
        send_error(client->sockfd, ERR_FILE_NOT_FOUND);
        return -1;
    }
    
    if (!has_read_access(msg->filename, client->username)) {
        log_message(LOG_LEVEL_WARNING, "READ failed: no access to %s (user: %s)", 
                   msg->filename, client->username);
        printf("[READ] Failed: user '%s' has no read access to '%s'\n", 
               client->username, msg->filename);
        send_error(client->sockfd, ERR_NO_READ_ACCESS);
        return -1;
    }
    
    // Try primary storage server first
    StorageServer* ss = get_storage_server(metadata->storage_server_id);
    
    // FAULT TOLERANCE: If primary SS is down, try replicas
    if (!ss || !ss->is_active) {
        log_message(LOG_LEVEL_WARNING, "Primary SS %d for file %s is unavailable, trying replicas",
                   metadata->storage_server_id, msg->filename);
        printf("[FAILOVER] Primary SS %d unavailable for '%s', checking replicas...\n",
               metadata->storage_server_id, msg->filename);
        
        // Get replica SS IDs
        int replica_ids[2];
        int num_replicas = get_file_replicas(msg->filename, replica_ids, 2);
        
        bool found_replica = false;
        for (int i = 0; i < num_replicas; i++) {
            ss = get_storage_server(replica_ids[i]);
            if (ss && ss->is_active) {
                log_message(LOG_LEVEL_INFO, "Using replica SS %d for file %s", ss->id, msg->filename);
                printf("[FAILOVER] Using replica SS %d for '%s'\n", ss->id, msg->filename);
                found_replica = true;
                break;
            }
        }
        
        if (!found_replica) {
            log_message(LOG_LEVEL_ERROR, "READ failed: no available SS for file %s", msg->filename);
            printf("[READ] Failed: all storage servers for '%s' are unavailable\n", msg->filename);
            send_error(client->sockfd, ERR_STORAGE_SERVER_UNAVAILABLE);
            return -1;
        }
    }
    
    // Return SS info to client
    SSInfoMsg ss_info;
    strncpy(ss_info.ss_ip, ss->ip, 15);
    ss_info.client_port = ss->client_port;
    
    send_message(client->sockfd, MSG_SS_INFO, &ss_info, sizeof(ss_info));
    
    log_response(client->ip, client->port, "READ", "SUCCESS", msg->filename);
    printf("[READ] User '%s' reading file '%s' from SS %s:%u\n",
           client->username, msg->filename, ss_info.ss_ip, ss_info.client_port);
    return 0;
}

int handle_create_command(ClientInfo* client, FileOpMsg* msg) {
    if (find_file(msg->filename)) {
        log_message(LOG_LEVEL_WARNING, "CREATE failed: file %s already exists (user: %s)", 
                   msg->filename, client->username);
        printf("[CREATE] Failed: file '%s' already exists (user: %s)\n", 
               msg->filename, client->username);
        send_error(client->sockfd, ERR_FILE_ALREADY_EXISTS);
        return -1;
    }
    
    // Get an available storage server
    StorageServer* ss = get_available_storage_server();
    if (!ss || !ss->is_active) {
        log_message(LOG_LEVEL_ERROR, "CREATE failed: no storage server available");
        printf("[CREATE] Failed: no storage server available\n");
        send_error(client->sockfd, ERR_STORAGE_SERVER_UNAVAILABLE);
        return -1;
    }
    
    // Send create command to SS using existing socket
    if (send_message(ss->sockfd, MSG_SS_CREATE_FILE, msg, sizeof(FileOpMsg)) < 0) {
        log_message(LOG_LEVEL_ERROR, "CREATE failed: cannot communicate with SS %d", ss->id);
        printf("[CREATE] Failed: cannot communicate with SS %d\n", ss->id);
        // Mark SS as inactive since communication failed
        mark_storage_server_inactive(ss->id);
        send_error(client->sockfd, ERR_STORAGE_SERVER_UNAVAILABLE);
        return -1;
    }
    
    // Wait for SS response
    MessageHeader ss_response;
    if (receive_message(ss->sockfd, &ss_response, NULL, 0) < 0) {
        log_message(LOG_LEVEL_ERROR, "CREATE failed: no response from SS %d", ss->id);
        printf("[CREATE] Failed: no response from SS %d\n", ss->id);
        // Mark SS as inactive since communication failed
        mark_storage_server_inactive(ss->id);
        send_error(client->sockfd, ERR_STORAGE_SERVER_UNAVAILABLE);
        return -1;
    }
    
    // Update heartbeat on successful response
    update_storage_server_heartbeat(ss->id);
    
    if (ss_response.type == MSG_RESPONSE_SUCCESS) {
        // Add file to Name Server's registry
        add_file(msg->filename, client->username, ss->id, ss->ip, ss->client_port);
        create_file_acl(msg->filename, client->username);
        
        // FAULT TOLERANCE: Replicate file to backup storage servers
        StorageServer* replicas[2];
        int num_replicas = get_replica_servers(ss->id, replicas, 2);
        
        for (int i = 0; i < num_replicas; i++) {
            if (replicas[i] && replicas[i]->is_active) {
                // Asynchronously replicate (fire-and-forget)
                if (send_message(replicas[i]->sockfd, MSG_SS_CREATE_FILE, msg, sizeof(FileOpMsg)) >= 0) {
                    add_file_replica(msg->filename, replicas[i]->id);
                    log_message(LOG_LEVEL_INFO, "Replicated file %s to SS %d", 
                               msg->filename, replicas[i]->id);
                    printf("[REPLICATION] File '%s' replicated to SS %d\n", 
                           msg->filename, replicas[i]->id);
                } else {
                    log_message(LOG_LEVEL_WARNING, "Failed to replicate file %s to SS %d",
                               msg->filename, replicas[i]->id);
                }
            }
        }
        
        send_success(client->sockfd);
        log_response(client->ip, client->port, "CREATE", "SUCCESS", msg->filename);
        printf("[CREATE] User '%s' created file '%s' on SS %d (with %d replicas)\n",
               client->username, msg->filename, ss->id, num_replicas);
        return 0;
    } else {
        log_message(LOG_LEVEL_WARNING, "CREATE failed: SS returned error %d", ss_response.error_code);
        printf("[CREATE] Failed: SS returned error for '%s'\n", msg->filename);
        send_error(client->sockfd, ss_response.error_code);
        return -1;
    }
}

int handle_write_command(ClientInfo* client, FileOpMsg* msg) {
    FileMetadata* metadata = find_file(msg->filename);
    
    if (!metadata) {
        log_message(LOG_LEVEL_WARNING, "WRITE failed: file %s not found (user: %s)", 
                   msg->filename, client->username);
        printf("[WRITE] Failed: file '%s' not found (user: %s)\n", 
               msg->filename, client->username);
        send_error(client->sockfd, ERR_FILE_NOT_FOUND);
        return -1;
    }
    
    if (!has_write_access(msg->filename, client->username)) {
        log_message(LOG_LEVEL_WARNING, "WRITE failed: no access to %s (user: %s)", 
                   msg->filename, client->username);
        printf("[WRITE] Failed: user '%s' has no write access to '%s'\n",
               client->username, msg->filename);
        send_error(client->sockfd, ERR_NO_WRITE_ACCESS);
        return -1;
    }
    
    // Try primary storage server first
    StorageServer* ss = get_storage_server(metadata->storage_server_id);
    
    // FAULT TOLERANCE: If primary SS is down, try replicas
    if (!ss || !ss->is_active) {
        log_message(LOG_LEVEL_WARNING, "Primary SS %d for file %s is unavailable, trying replicas",
                   metadata->storage_server_id, msg->filename);
        printf("[FAILOVER] Primary SS %d unavailable for '%s', checking replicas...\n",
               metadata->storage_server_id, msg->filename);
        
        // Get replica SS IDs
        int replica_ids[2];
        int num_replicas = get_file_replicas(msg->filename, replica_ids, 2);
        
        bool found_replica = false;
        for (int i = 0; i < num_replicas; i++) {
            ss = get_storage_server(replica_ids[i]);
            if (ss && ss->is_active) {
                log_message(LOG_LEVEL_INFO, "Using replica SS %d for file %s", ss->id, msg->filename);
                printf("[FAILOVER] Using replica SS %d for '%s'\n", ss->id, msg->filename);
                found_replica = true;
                break;
            }
        }
        
        if (!found_replica) {
            log_message(LOG_LEVEL_ERROR, "WRITE failed: no available SS for file %s", msg->filename);
            printf("[WRITE] Failed: all storage servers for '%s' are unavailable\n", msg->filename);
            send_error(client->sockfd, ERR_STORAGE_SERVER_UNAVAILABLE);
            return -1;
        }
    }
    
    // Return SS info to client for direct connection
    SSInfoMsg ss_info;
    strncpy(ss_info.ss_ip, ss->ip, 15);
    ss_info.client_port = ss->client_port;
    
    send_message(client->sockfd, MSG_SS_INFO, &ss_info, sizeof(ss_info));
    
    log_response(client->ip, client->port, "WRITE", "SUCCESS", msg->filename);
    printf("[WRITE] User '%s' starting write to '%s' sentence %d on SS %s:%u\n",
           client->username, msg->filename, msg->sentence_index, 
           ss_info.ss_ip, ss_info.client_port);
    return 0;
}

int handle_delete_command(ClientInfo* client, FileOpMsg* msg) {
    FileMetadata* metadata = find_file(msg->filename);
    
    if (!metadata) {
        log_message(LOG_LEVEL_WARNING, "DELETE failed: file %s not found (user: %s)", 
                   msg->filename, client->username);
        printf("[DELETE] Failed: file '%s' not found (user: %s)\n", 
               msg->filename, client->username);
        send_error(client->sockfd, ERR_FILE_NOT_FOUND);
        return -1;
    }
    
    // Only owner can delete
    if (strcmp(metadata->owner, client->username) != 0) {
        log_message(LOG_LEVEL_WARNING, "DELETE failed: %s not owner of %s", 
                   client->username, msg->filename);
        printf("[DELETE] Failed: user '%s' is not owner of '%s' (owner: %s)\n",
               client->username, msg->filename, metadata->owner);
        send_error(client->sockfd, ERR_NOT_OWNER);
        return -1;
    }
    
    // Get the storage server
    StorageServer* ss = get_storage_server(metadata->storage_server_id);
    if (!ss || !ss->is_active) {
        log_message(LOG_LEVEL_ERROR, "DELETE failed: SS unavailable");
        printf("[DELETE] Failed: storage server unavailable\n");
        send_error(client->sockfd, ERR_STORAGE_SERVER_UNAVAILABLE);
        return -1;
    }
    
    // Forward delete request to storage server using existing socket
    send_message(ss->sockfd, MSG_SS_DELETE_FILE, msg, sizeof(FileOpMsg));
    
    MessageHeader ss_response;
    receive_message(ss->sockfd, &ss_response, NULL, 0);
    
    // Update heartbeat on successful response
    update_storage_server_heartbeat(ss->id);
    
    if (ss_response.type == MSG_RESPONSE_SUCCESS) {
        remove_file(msg->filename);
        delete_file_acl(msg->filename);
        send_success(client->sockfd);
        log_response(client->ip, client->port, "DELETE", "SUCCESS", msg->filename);
        printf("[DELETE] User '%s' deleted file '%s'\n", client->username, msg->filename);
        return 0;
    } else {
        log_message(LOG_LEVEL_WARNING, "DELETE failed: SS returned error");
        printf("[DELETE] Failed: SS error for '%s'\n", msg->filename);
        send_error(client->sockfd, ss_response.error_code);
        return -1;
    }
}

int handle_info_command(ClientInfo* client, FileOpMsg* msg) {
    FileMetadata* metadata = find_file(msg->filename);
    
    if (!metadata) {
        send_error(client->sockfd, ERR_FILE_NOT_FOUND);
        return -1;
    }
    
    // Get Storage Server info to fetch actual file size
    StorageServer* ss = get_storage_server(metadata->storage_server_id);
    if (ss && ss->is_active) {
        // Build file path and get stats
        char filepath[512];
        snprintf(filepath, sizeof(filepath), "data/storage_servers/ss%d/files/%s",
                ss->id, msg->filename);
        
        // Get file size
        FILE* fp = fopen(filepath, "r");
        if (fp) {
            fseek(fp, 0, SEEK_END);
            metadata->size_bytes = ftell(fp);
            fclose(fp);
            
            // Re-read to count words/chars
            fp = fopen(filepath, "r");
            if (fp) {
                char* content = malloc(metadata->size_bytes + 1);
                fread(content, 1, metadata->size_bytes, fp);
                content[metadata->size_bytes] = '\0';
                fclose(fp);
                
                metadata->char_count = metadata->size_bytes;
                metadata->word_count = count_words(content);
                free(content);
            }
        }
    }
    
    // Send metadata to client
    send_message(client->sockfd, MSG_RESPONSE_DATA, metadata, sizeof(FileMetadata));
    
    log_response(client->ip, client->port, "INFO", "SUCCESS", msg->filename);
    printf("[INFO] User '%s' requested info for '%s' (size: %ld bytes, words: %d)\n",
           client->username, msg->filename, metadata->size_bytes, metadata->word_count);
    return 0;
}

int handle_stream_command(ClientInfo* client, FileOpMsg* msg) {
    // Same as READ - return SS info
    return handle_read_command(client, msg);
}

int handle_list_users_command(ClientInfo* client) {
    char response[8192] = "";
    
    pthread_mutex_lock(&user_list_mutex);
    for (int i = 0; i < connected_user_count; i++) {
        strcat(response, connected_users[i]);
        strcat(response, "\n");
    }
    int count = connected_user_count;
    pthread_mutex_unlock(&user_list_mutex);
    
    if (count > 0) {
        send_message(client->sockfd, MSG_RESPONSE_DATA, response, strlen(response) + 1);
    } else {
        send_message(client->sockfd, MSG_RESPONSE_DATA, "No users connected\n", 20);
    }
    
    log_response(client->ip, client->port, "LIST", "SUCCESS", "");
    printf("[LIST] User '%s' listed %d connected users\n", client->username, count);
    return 0;
}

int handle_add_access_command(ClientInfo* client, FileOpMsg* msg) {
    FileMetadata* metadata = find_file(msg->filename);
    
    if (!metadata) {
        send_error(client->sockfd, ERR_FILE_NOT_FOUND);
        return -1;
    }
    
    if (strcmp(metadata->owner, client->username) != 0) {
        send_error(client->sockfd, ERR_NOT_OWNER);
        return -1;
    }
    
    // msg->content contains username, msg->sentence_index contains access type
    AccessType access = (AccessType)msg->sentence_index;
    add_user_access(msg->filename, msg->content, access);
    
    send_success(client->sockfd);
    log_response(client->ip, client->port, "ADDACCESS", "SUCCESS", msg->filename);
    printf("[ACCESS] User '%s' granted %s access to '%s' for user '%s'\n",
           client->username, 
           (access == ACCESS_READ) ? "READ" : (access == ACCESS_WRITE) ? "READ+WRITE" : "UNKNOWN",
           msg->filename, msg->content);
    return 0;
}

int handle_remove_access_command(ClientInfo* client, FileOpMsg* msg) {
    FileMetadata* metadata = find_file(msg->filename);
    
    if (!metadata) {
        send_error(client->sockfd, ERR_FILE_NOT_FOUND);
        return -1;
    }
    
    if (strcmp(metadata->owner, client->username) != 0) {
        send_error(client->sockfd, ERR_NOT_OWNER);
        return -1;
    }
    
    remove_user_access(msg->filename, msg->content);
    
    send_success(client->sockfd);
    log_response(client->ip, client->port, "REMACCESS", "SUCCESS", msg->filename);
    printf("[ACCESS] User '%s' removed access to '%s' for user '%s'\n",
           client->username, msg->filename, msg->content);
    return 0;
}

int handle_exec_command(ClientInfo* client, FileOpMsg* msg) {
    // Get file content from SS, execute on NM, return output to client
    FileMetadata* metadata = find_file(msg->filename);
    
    if (!metadata) {
        send_error(client->sockfd, ERR_FILE_NOT_FOUND);
        return -1;
    }
    
    if (!has_read_access(msg->filename, client->username)) {
        send_error(client->sockfd, ERR_NO_READ_ACCESS);
        return -1;
    }
    
    // Try primary storage server first
    StorageServer* ss = get_storage_server(metadata->storage_server_id);
    
    // FAULT TOLERANCE: If primary SS is down, try replicas
    if (!ss || !ss->is_active) {
        log_message(LOG_LEVEL_WARNING, "Primary SS %d for file %s is unavailable, trying replicas",
                   metadata->storage_server_id, msg->filename);
        printf("[FAILOVER] Primary SS %d unavailable for '%s', checking replicas...\n",
               metadata->storage_server_id, msg->filename);
        
        // Get replica SS IDs
        int replica_ids[2];
        int num_replicas = get_file_replicas(msg->filename, replica_ids, 2);
        
        bool found_replica = false;
        for (int i = 0; i < num_replicas; i++) {
            ss = get_storage_server(replica_ids[i]);
            if (ss && ss->is_active) {
                log_message(LOG_LEVEL_INFO, "Using replica SS %d for file %s", ss->id, msg->filename);
                printf("[FAILOVER] Using replica SS %d for '%s'\n", ss->id, msg->filename);
                found_replica = true;
                break;
            }
        }
        
        if (!found_replica) {
            log_message(LOG_LEVEL_ERROR, "EXEC failed: no available SS for file %s", msg->filename);
            printf("[EXEC] Failed: all storage servers for '%s' are unavailable\n", msg->filename);
            send_error(client->sockfd, ERR_STORAGE_SERVER_UNAVAILABLE);
            return -1;
        }
    }
    
    // Request file content from SS
    if (send_message(ss->sockfd, MSG_SS_GET_CONTENT, msg, sizeof(FileOpMsg)) < 0) {
        log_message(LOG_LEVEL_ERROR, "Failed to send content request to SS %d", ss->id);
        mark_storage_server_inactive(ss->id);
        send_error(client->sockfd, ERR_STORAGE_SERVER_UNAVAILABLE);
        return -1;
    }
    
    MessageHeader ss_response;
    char file_content[65536];
    if (receive_message(ss->sockfd, &ss_response, file_content, sizeof(file_content)) < 0) {
        log_message(LOG_LEVEL_ERROR, "Failed to receive content from SS %d", ss->id);
        mark_storage_server_inactive(ss->id);
        send_error(client->sockfd, ERR_STORAGE_SERVER_UNAVAILABLE);
        return -1;
    }
    
    // Update heartbeat on successful response
    update_storage_server_heartbeat(ss->id);
    
    if (ss_response.type == MSG_RESPONSE_ERROR) {
        send_error(client->sockfd, ss_response.error_code);
        return -1;
    }
    
    // Execute commands - each sentence (delimited by . ! ?) is a command
    char output[65536] = {0};
    size_t output_pos = 0;
    
    // Parse sentences and execute each one
    char* pos = file_content;
    char command[1024];
    int cmd_pos = 0;
    
    while (*pos != '\0') {
        if (*pos == '.' || *pos == '!' || *pos == '?') {
            // End of sentence - execute it
            if (cmd_pos > 0) {
                command[cmd_pos] = '\0';
                
                // Trim leading/trailing whitespace
                char* start = command;
                while (*start && (*start == ' ' || *start == '\t' || *start == '\n')) start++;
                
                if (*start) {
                    // Execute this command
                    FILE* fp = popen(start, "r");
                    if (fp) {
                        char line_output[4096];
                        while (fgets(line_output, sizeof(line_output), fp)) {
                            size_t line_len = strlen(line_output);
                            if (output_pos + line_len < sizeof(output) - 1) {
                                strcpy(output + output_pos, line_output);
                                output_pos += line_len;
                            }
                        }
                        pclose(fp);
                    } else {
                        snprintf(output + output_pos, sizeof(output) - output_pos, 
                                 "Error executing: %s\n", start);
                        output_pos = strlen(output);
                    }
                }
                
                cmd_pos = 0;
            }
            pos++;
        } else {
            // Add character to current command
            if (cmd_pos < (int)sizeof(command) - 1) {
                command[cmd_pos++] = *pos;
            }
            pos++;
        }
    }
    
    // Execute last command if no delimiter at end
    if (cmd_pos > 0) {
        command[cmd_pos] = '\0';
        char* start = command;
        while (*start && (*start == ' ' || *start == '\t' || *start == '\n')) start++;
        
        if (*start) {
            FILE* fp = popen(start, "r");
            if (fp) {
                char line_output[4096];
                while (fgets(line_output, sizeof(line_output), fp)) {
                    size_t line_len = strlen(line_output);
                    if (output_pos + line_len < sizeof(output) - 1) {
                        strcpy(output + output_pos, line_output);
                        output_pos += line_len;
                    }
                }
                pclose(fp);
            }
        }
    }
    
    if (output_pos == 0) {
        strcpy(output, "No output from commands\n");
    }
    
    // Send output back to client
    send_message(client->sockfd, MSG_RESPONSE_DATA, output, strlen(output) + 1);
    log_response(client->ip, client->port, "EXEC", "SUCCESS", msg->filename);
    printf("[EXEC] User '%s' executed file '%s'\n", client->username, msg->filename);
    return 0;
}

int handle_undo_command(ClientInfo* client, FileOpMsg* msg) {
    FileMetadata* metadata = find_file(msg->filename);
    
    if (!metadata) {
        send_error(client->sockfd, ERR_FILE_NOT_FOUND);
        return -1;
    }
    
    if (!has_write_access(msg->filename, client->username)) {
        send_error(client->sockfd, ERR_NO_WRITE_ACCESS);
        return -1;
    }
    
    // Return SS info for direct undo operation
    SSInfoMsg ss_info;
    strncpy(ss_info.ss_ip, metadata->storage_server_ip, 15);
    ss_info.client_port = metadata->storage_server_port;
    
    send_message(client->sockfd, MSG_SS_INFO, &ss_info, sizeof(ss_info));
    printf("[UNDO] User '%s' requested undo for '%s'\n", client->username, msg->filename);
    return 0;
}

int handle_view_command(ClientInfo* client, MessageHeader* header, void* data) {
    (void)header;
    
    FileOpMsg* msg = (FileOpMsg*)data;
    uint32_t flags = msg->word_index;  // Flags passed via word_index
    bool show_all = (flags & 0x01) != 0;      // -a flag
    bool show_long = (flags & 0x02) != 0;     // -l flag
    
    // Get list of files
    char** filenames = NULL;
    int count = 0;
    
    if (show_all) {
        get_all_files(&filenames, &count);
    } else {
        get_files_for_user(client->username, &filenames, &count);
    }
    
    char response[8192] = "";
    
    if (show_long) {
        // Detailed listing
        strcat(response, "---------------------------------------------------------\n");
        strcat(response, "|  Filename  | Words | Chars | Last Access Time | Owner |\n");
        strcat(response, "|------------|-------|-------|------------------|-------|\n");
        
        for (int i = 0; i < count; i++) {
            FileMetadata* metadata = find_file(filenames[i]);
            if (metadata) {
                // Get actual file stats
                StorageServer* ss = get_storage_server(metadata->storage_server_id);
                if (ss && ss->is_active) {
                    char filepath[512];
                    snprintf(filepath, sizeof(filepath), "data/storage_servers/ss%d/files/%s",
                            ss->id, filenames[i]);
                    
                    FILE* fp = fopen(filepath, "r");
                    if (fp) {
                        fseek(fp, 0, SEEK_END);
                        metadata->size_bytes = ftell(fp);
                        fseek(fp, 0, SEEK_SET);
                        
                        char* content = malloc(metadata->size_bytes + 1);
                        if (content) {
                            fread(content, 1, metadata->size_bytes, fp);
                            content[metadata->size_bytes] = '\0';
                            metadata->char_count = metadata->size_bytes;
                            metadata->word_count = count_words(content);
                            free(content);
                        }
                        fclose(fp);
                    }
                }
                
                char line[256];
                snprintf(line, sizeof(line), "| %-10s | %5d | %5d | %-16s | %-5s |\n",
                        metadata->filename,
                        metadata->word_count,
                        metadata->char_count,
                        metadata->accessed_time,
                        metadata->owner);
                strcat(response, line);
            }
            free(filenames[i]);
        }
        strcat(response, "---------------------------------------------------------\n");
    } else {
        // Simple listing
        for (int i = 0; i < count; i++) {
            strcat(response, filenames[i]);
            strcat(response, "\n");
            free(filenames[i]);
        }
    }
    
    free(filenames);
    
    if (count > 0 || show_long) {
        send_message(client->sockfd, MSG_RESPONSE_DATA, response, strlen(response) + 1);
    } else {
        send_message(client->sockfd, MSG_RESPONSE_DATA, "No files found\n", 15);
    }
    
    log_response(client->ip, client->port, "VIEW", "SUCCESS", "");
    printf("[VIEW] User '%s' viewed %d files (flags: %s%s)\n",
           client->username, count,
           show_all ? "all " : "",
           show_long ? "detailed" : "simple");
    return 0;
}

int handle_request_access_command(ClientInfo* client, FileOpMsg* msg) {
    FileMetadata* metadata = find_file(msg->filename);
    
    if (!metadata) {
        send_error(client->sockfd, ERR_FILE_NOT_FOUND);
        log_message(LOG_LEVEL_WARNING, "REQUESTACCESS failed: file %s not found (user: %s)", 
                   msg->filename, client->username);
        return -1;
    }
    
    // Check if user already has access
    if (has_write_access(msg->filename, client->username) || 
        has_read_access(msg->filename, client->username)) {
        send_error(client->sockfd, ERR_INVALID_OPERATION);
        log_message(LOG_LEVEL_WARNING, "REQUESTACCESS failed: user %s already has access to %s", 
                   client->username, msg->filename);
        printf("[ACCESS REQUEST] Failed: user '%s' already has access to '%s'\n",
               client->username, msg->filename);
        return -1;
    }
    
    // msg->sentence_index contains access type (ACCESS_READ or ACCESS_WRITE)
    AccessType requested_access = (AccessType)msg->sentence_index;
    
    // Submit access request
    AccessRequestQueue* queue = get_access_request_queue();
    uint64_t request_id = submit_access_request(queue, client->username, msg->filename, 
                                                 metadata->owner, requested_access);
    
    if (request_id > 0) {
        // Send back the request ID
        char response[256];
        snprintf(response, sizeof(response), "Access request submitted. Request ID: %lu\n", request_id);
        send_message(client->sockfd, MSG_RESPONSE_DATA, response, strlen(response) + 1);
        log_response(client->ip, client->port, "REQUESTACCESS", "SUCCESS", msg->filename);
        return 0;
    } else {
        send_error(client->sockfd, ERR_INVALID_OPERATION);
        log_message(LOG_LEVEL_WARNING, "REQUESTACCESS failed: could not submit request");
        return -1;
    }
}

int handle_view_requests_command(ClientInfo* client) {
    AccessRequestQueue* queue = get_access_request_queue();
    AccessRequest pending_requests[MAX_ACCESS_REQUESTS];
    
    int count = get_pending_requests(queue, client->username, pending_requests, MAX_ACCESS_REQUESTS);
    
    if (count <= 0) {
        send_message(client->sockfd, MSG_RESPONSE_DATA, "No pending access requests\n", 28);
        log_response(client->ip, client->port, "VIEWREQUESTS", "SUCCESS", "");
        printf("[VIEW REQUESTS] User '%s' has no pending requests\n", client->username);
        return 0;
    }
    
    char response[8192] = "";
    strcat(response, "Pending Access Requests:\n");
    strcat(response, "-------------------------\n");
    
    for (int i = 0; i < count; i++) {
        char line[512];
        snprintf(line, sizeof(line), 
                 "Request ID: %lu\n  User: %s\n  File: %s\n  Access: %s\n  Time: %s\n\n",
                 pending_requests[i].request_id,
                 pending_requests[i].requester,
                 pending_requests[i].filename,
                 pending_requests[i].requested_access == ACCESS_READ ? "READ" : "WRITE",
                 ctime(&pending_requests[i].timestamp));
        strcat(response, line);
    }
    
    send_message(client->sockfd, MSG_RESPONSE_DATA, response, strlen(response) + 1);
    log_response(client->ip, client->port, "VIEWREQUESTS", "SUCCESS", "");
    printf("[VIEW REQUESTS] User '%s' has %d pending requests\n", client->username, count);
    return 0;
}

int handle_approve_request_command(ClientInfo* client, FileOpMsg* msg) {
    // Reconstruct request_id from word_index and sentence_index
    uint64_t request_id = ((uint64_t)msg->sentence_index << 32) | (uint64_t)msg->word_index;
    
    AccessRequestQueue* queue = get_access_request_queue();
    int result = approve_access_request(queue, request_id, client->username);
    
    if (result == 0) {
        // Access approved - now actually grant the access
        pthread_mutex_lock(&queue->lock);
        AccessRequest* req = get_request_by_id(queue, request_id);
        if (req && req->status == 1) {  // approved
            add_user_access(req->filename, req->requester, req->requested_access);
        }
        pthread_mutex_unlock(&queue->lock);
        
        send_success(client->sockfd);
        log_response(client->ip, client->port, "APPROVE", "SUCCESS", "");
        return 0;
    } else {
        send_error(client->sockfd, ERR_INVALID_OPERATION);
        log_message(LOG_LEVEL_WARNING, "APPROVE failed: result=%d", result);
        return -1;
    }
}

int handle_deny_request_command(ClientInfo* client, FileOpMsg* msg) {
    // Reconstruct request_id from word_index and sentence_index
    uint64_t request_id = ((uint64_t)msg->sentence_index << 32) | (uint64_t)msg->word_index;
    
    AccessRequestQueue* queue = get_access_request_queue();
    int result = deny_access_request(queue, request_id, client->username);
    
    if (result == 0) {
        send_success(client->sockfd);
        log_response(client->ip, client->port, "DENY", "SUCCESS", "");
        return 0;
    } else {
        send_error(client->sockfd, ERR_INVALID_OPERATION);
        log_message(LOG_LEVEL_WARNING, "DENY failed: result=%d", result);
        return -1;
    }
}

int handle_create_folder_command(ClientInfo* client, FileOpMsg* msg) {
    // Get an available storage server
    StorageServer* ss = get_available_storage_server();
    if (!ss || !ss->is_active) {
        log_message(LOG_LEVEL_ERROR, "CREATEFOLDER failed: no storage server available");
        printf("[CREATEFOLDER] Failed: no storage server available\n");
        send_error(client->sockfd, ERR_STORAGE_SERVER_UNAVAILABLE);
        return -1;
    }
    
    // Send create folder command to SS
    if (send_message(ss->sockfd, MSG_SS_CREATE_FOLDER, msg, sizeof(FileOpMsg)) < 0) {
        log_message(LOG_LEVEL_ERROR, "CREATEFOLDER failed: cannot communicate with SS %d", ss->id);
        send_error(client->sockfd, ERR_STORAGE_SERVER_UNAVAILABLE);
        return -1;
    }
    
    // Wait for SS response
    MessageHeader ss_response;
    if (receive_message(ss->sockfd, &ss_response, NULL, 0) < 0) {
        log_message(LOG_LEVEL_ERROR, "CREATEFOLDER failed: no response from SS %d", ss->id);
        send_error(client->sockfd, ERR_STORAGE_SERVER_UNAVAILABLE);
        return -1;
    }
    
    // Update heartbeat on successful response
    update_storage_server_heartbeat(ss->id);
    
    if (ss_response.type == MSG_RESPONSE_SUCCESS) {
        // Add folder to NM registry (folders are treated like files with special marker)
        add_file(msg->filename, client->username, ss->id, ss->ip, ss->client_port);
        
        send_success(client->sockfd);
        log_response(client->ip, client->port, "CREATEFOLDER", "SUCCESS", msg->filename);
        printf("[CREATEFOLDER] User '%s' created folder '%s' on SS %d\n",
               client->username, msg->filename, ss->id);
        return 0;
    } else {
        log_message(LOG_LEVEL_WARNING, "CREATEFOLDER failed: SS returned error %d", ss_response.error_code);
        send_error(client->sockfd, ss_response.error_code);
        return -1;
    }
}

int handle_move_file_command(ClientInfo* client, FileOpMsg* msg) {
    // msg->filename = source file
    // msg->content = destination folder
    
    FileMetadata* metadata = find_file(msg->filename);
    if (!metadata) {
        send_error(client->sockfd, ERR_FILE_NOT_FOUND);
        log_message(LOG_LEVEL_WARNING, "MOVE failed: file %s not found", msg->filename);
        return -1;
    }
    
    // Check if user has write access or is owner
    if (!has_write_access(msg->filename, client->username) && 
        strcmp(metadata->owner, client->username) != 0) {
        send_error(client->sockfd, ERR_NO_WRITE_ACCESS);
        log_message(LOG_LEVEL_WARNING, "MOVE failed: user %s has no write access to %s",
                   client->username, msg->filename);
        return -1;
    }
    
    // Get storage server
    StorageServer* ss = get_storage_server(metadata->storage_server_id);
    if (!ss || !ss->is_active) {
        send_error(client->sockfd, ERR_STORAGE_SERVER_UNAVAILABLE);
        return -1;
    }
    
    // Send move command to SS
    send_message(ss->sockfd, MSG_SS_MOVE_FILE, msg, sizeof(FileOpMsg));
    
    MessageHeader ss_response;
    receive_message(ss->sockfd, &ss_response, NULL, 0);
    
    // Update heartbeat on successful response
    update_storage_server_heartbeat(ss->id);
    
    if (ss_response.type == MSG_RESPONSE_SUCCESS) {
        // Update file metadata - new filename includes folder path
        char new_filename[MAX_FILENAME_LEN];
        const char* base_filename = strrchr(msg->filename, '/');
        if (base_filename) {
            base_filename++;
        } else {
            base_filename = msg->filename;
        }
        snprintf(new_filename, sizeof(new_filename), "%s/%s", msg->content, base_filename);
        
        // Rename ACL to preserve permissions
        rename_file_acl(msg->filename, new_filename);
        
        // Remove old file entry and add new one
        remove_file(msg->filename);
        add_file(new_filename, metadata->owner, ss->id, ss->ip, ss->client_port);
        
        send_success(client->sockfd);
        log_response(client->ip, client->port, "MOVE", "SUCCESS", msg->filename);
        printf("[MOVE] User '%s' moved file '%s' to folder '%s'\n",
               client->username, msg->filename, msg->content);
        return 0;
    } else {
        send_error(client->sockfd, ss_response.error_code);
        return -1;
    }
}

int handle_view_folder_command(ClientInfo* client, FileOpMsg* msg) {
    // msg->filename = folder path
    
    FileMetadata* metadata = find_file(msg->filename);
    if (!metadata) {
        send_error(client->sockfd, ERR_FILE_NOT_FOUND);
        log_message(LOG_LEVEL_WARNING, "VIEWFOLDER failed: folder %s not found", msg->filename);
        return -1;
    }
    
    // Get storage server and forward request
    StorageServer* ss = get_storage_server(metadata->storage_server_id);
    if (!ss || !ss->is_active) {
        send_error(client->sockfd, ERR_STORAGE_SERVER_UNAVAILABLE);
        return -1;
    }
    
    // Forward VIEW_FOLDER request to SS
    send_message(ss->sockfd, MSG_VIEW_FOLDER, msg, sizeof(FileOpMsg));
    
    MessageHeader ss_response;
    char buffer[8192];
    receive_message(ss->sockfd, &ss_response, buffer, sizeof(buffer));
    
    // Update heartbeat on successful response
    update_storage_server_heartbeat(ss->id);
    
    if (ss_response.type == MSG_RESPONSE_DATA) {
        // Forward the folder listing to client
        send_message(client->sockfd, MSG_RESPONSE_DATA, buffer, strlen(buffer) + 1);
        log_response(client->ip, client->port, "VIEWFOLDER", "SUCCESS", msg->filename);
        printf("[VIEWFOLDER] User '%s' viewed folder '%s'\n", client->username, msg->filename);
        return 0;
    } else {
        send_error(client->sockfd, ss_response.error_code);
        return -1;
    }
}

