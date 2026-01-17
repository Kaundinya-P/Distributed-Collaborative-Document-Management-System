#include "nm_server.h"
#include "file_manager.h"
#include "storage_manager.h"
#include "access_control.h"
#include "cache.h"
#include "client_handler.h"
#include "access_request.h"
#include "heartbeat.h"
#include "../common/network.h"
#include "../common/protocol.h"
#include "../common/logging.h"
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <unistd.h>
#include <errno.h>

static int server_socket = -1;
static int ss_socket = -1;
static bool running = false;
static LRUCache* file_cache = NULL;
static AccessRequestQueue access_queue;

int nm_server_init(int port) {
    // Initialize all subsystems
    if (file_manager_init() < 0) {
        log_message(LOG_LEVEL_ERROR, "Failed to initialize file manager");
        return -1;
    }
    
    if (storage_manager_init() < 0) {
        log_message(LOG_LEVEL_ERROR, "Failed to initialize storage manager");
        return -1;
    }
    
    if (access_control_init() < 0) {
        log_message(LOG_LEVEL_ERROR, "Failed to initialize access control");
        return -1;
    }
    
    // Load persisted file metadata
    load_file_metadata_from_disk();
    
    // BONUS: Initialize access request system
    if (init_access_request_system(&access_queue) < 0) {
        log_message(LOG_LEVEL_ERROR, "Failed to initialize access request system");
        return -1;
    }
    
    file_cache = cache_init(100);
    if (!file_cache) {
        log_message(LOG_LEVEL_ERROR, "Failed to initialize cache");
        return -1;
    }
    
    // Initialize heartbeat monitoring
    if (init_heartbeat_monitor() < 0) {
        log_message(LOG_LEVEL_ERROR, "Failed to initialize heartbeat monitor");
        return -1;
    }
    
    // Create server socket for clients
    server_socket = create_server_socket(port);
    if (server_socket < 0) {
        log_message(LOG_LEVEL_ERROR, "Failed to create client server socket");
        return -1;
    }
    
    // Create server socket for storage servers (port + 1)
    ss_socket = create_server_socket(port + 1);
    if (ss_socket < 0) {
        log_message(LOG_LEVEL_ERROR, "Failed to create SS server socket");
        close_socket(server_socket);
        return -1;
    }
    
    running = true;
    log_message(LOG_LEVEL_INFO, "Name Server initialized on port %d", port);
    printf("Name Server running on port %d\n", port);
    printf("Storage Server port: %d\n", port + 1);
    
    // Start heartbeat monitoring
    if (start_heartbeat_monitor() < 0) {
        log_message(LOG_LEVEL_ERROR, "Failed to start heartbeat monitor");
    }
    
    return 0;
}

void* handle_storage_server(void* arg) {
    int sockfd = *(int*)arg;
    free(arg);
    
    char ss_ip[16];
    uint16_t ss_port;
    
    // Receive SS registration
    MessageHeader header;
    SSRegisterMsg ss_msg;
    
    if (receive_message(sockfd, &header, &ss_msg, sizeof(ss_msg)) < 0) {
        log_message(LOG_LEVEL_ERROR, "Failed to receive SS registration");
        close_socket(sockfd);
        return NULL;
    }
    
    if (header.type == MSG_SS_REGISTER) {
        int ss_id = register_storage_server(sockfd, ss_msg.ss_ip, ss_msg.nm_port, 
                                            ss_msg.client_port, ss_msg.ss_id);
        
        if (ss_id > 0) {
            // Receive file list if num_files > 0
            if (ss_msg.num_files > 0) {
                log_message(LOG_LEVEL_INFO, "Receiving %d files from SS %d", 
                           ss_msg.num_files, ss_id);
                
                for (uint32_t i = 0; i < ss_msg.num_files; i++) {
                    char filename[MAX_FILENAME_LEN];
                    ssize_t received = recv(sockfd, filename, MAX_FILENAME_LEN, 0);
                    if (received > 0) {
                        filename[MAX_FILENAME_LEN - 1] = '\0';
                        
                        // Only register if file doesn't already exist (preserve owner)
                        FileMetadata* existing = find_file(filename);
                        if (!existing) {
                            add_file(filename, "system", ss_id, ss_msg.ss_ip, ss_msg.client_port);
                            log_message(LOG_LEVEL_INFO, "Registered new file: %s from SS %d", 
                                       filename, ss_id);
                        } else {
                            log_message(LOG_LEVEL_INFO, "File %s already exists, preserving metadata", filename);
                        }
                    }
                }
            }
            
            send_success(sockfd);
            log_message(LOG_LEVEL_INFO, "Storage Server %d registered with %d files", 
                       ss_id, ss_msg.num_files);
            printf("Storage Server %d connected from %s\n", ss_id, ss_msg.ss_ip);
            
            // Replicate existing files to new storage server
            char** all_files = NULL;
            int file_count = 0;
            get_all_files(&all_files, &file_count);
            
            printf("[REPLICATION] Found %d total files in system\n", file_count);
            
            int replicated = 0;
            int failed = 0;
            for (int i = 0; i < file_count; i++) {
                FileMetadata* metadata = find_file(all_files[i]);
                if (metadata && metadata->storage_server_id != ss_id) {
                    printf("[REPLICATION] File '%s' on SS %d, trying to replicate to SS %d\n", 
                           all_files[i], metadata->storage_server_id, ss_id);
                    // This file exists on another SS, replicate to new SS
                    StorageServer* source_ss = get_storage_server(metadata->storage_server_id);
                    if (source_ss && source_ss->is_active) {
                        printf("[REPLICATION] Source SS %d is active, requesting content\n", source_ss->id);
                        // Request file content from source SS
                        FileOpMsg req_msg;
                        memset(&req_msg, 0, sizeof(req_msg));
                        strncpy(req_msg.filename, all_files[i], MAX_FILENAME_LEN - 1);
                        
                        if (send_message(source_ss->sockfd, MSG_SS_GET_CONTENT, &req_msg, sizeof(req_msg)) == 0) {
                            MessageHeader resp_header;
                            char content[65536];
                            int recv_result = receive_message(source_ss->sockfd, &resp_header, content, sizeof(content));
                            if (recv_result >= 0 && resp_header.type != MSG_RESPONSE_ERROR) {
                                // Send content to new SS to create replica
                                FileOpMsg create_msg;
                                memset(&create_msg, 0, sizeof(create_msg));
                                strncpy(create_msg.filename, all_files[i], MAX_FILENAME_LEN - 1);
                                strncpy(create_msg.username, metadata->owner, MAX_USERNAME_LEN - 1);
                                memcpy(create_msg.content, content, sizeof(create_msg.content));
                                
                                if (send_message(sockfd, MSG_SS_CREATE_FILE, &create_msg, sizeof(create_msg)) == 0) {
                                    MessageHeader create_resp;
                                    int create_result = receive_message(sockfd, &create_resp, NULL, 0);
                                    if (create_result >= 0 && create_resp.type == MSG_RESPONSE_SUCCESS) {
                                        add_file_replica(all_files[i], ss_id);
                                        replicated++;
                                    } else {
                                        failed++;
                                    }
                                } else {
                                    failed++;
                                }
                            } else if (recv_result < 0) {
                                // Source SS connection failed
                                log_message(LOG_LEVEL_WARNING, "Source SS %d connection lost during replication", 
                                           source_ss->id);
                                mark_storage_server_inactive(source_ss->id);
                                failed++;
                            } else {
                                failed++;
                            }
                        } else {
                            // Source SS connection failed
                            log_message(LOG_LEVEL_WARNING, "Cannot reach source SS %d for replication", 
                                       source_ss->id);
                            mark_storage_server_inactive(source_ss->id);
                            failed++;
                        }
                    } else {
                        // Source SS not available
                        failed++;
                    }
                }
                free(all_files[i]);
            }
            free(all_files);
            
            if (replicated > 0) {
                log_message(LOG_LEVEL_INFO, "Replicated %d existing files to SS %d (%d failed)", 
                           replicated, ss_id, failed);
                printf("Replicated %d existing files to Storage Server %d", replicated, ss_id);
                if (failed > 0) {
                    printf(" (%d failed due to unavailable source)\n", failed);
                } else {
                    printf("\n");
                }
            } else if (file_count > 0) {
                printf("No files replicated to Storage Server %d (all source servers unavailable)\n", ss_id);
            }
            
            // Keep connection alive - monitor for disconnection
            while (running) {
                // Test if connection is still alive by trying to peek at socket
                char test_byte;
                ssize_t result = recv(sockfd, &test_byte, 1, MSG_PEEK | MSG_DONTWAIT);
                
                if (result == 0) {
                    // Connection closed by storage server
                    log_message(LOG_LEVEL_WARNING, "SS %d disconnected (connection closed)", ss_id);
                    printf("[DISCONNECT] Storage Server %d disconnected\n", ss_id);
                    mark_storage_server_inactive(ss_id);
                    close_socket(sockfd);  // Clean up the socket
                    break;
                } else if (result < 0) {
                    // Check errno to see if it's just EAGAIN/EWOULDBLOCK (no data available)
                    if (errno != EAGAIN && errno != EWOULDBLOCK) {
                        // Real error - connection lost
                        log_message(LOG_LEVEL_WARNING, "SS %d connection lost (error: %d)", ss_id, errno);
                        printf("[DISCONNECT] Storage Server %d connection lost\n", ss_id);
                        mark_storage_server_inactive(ss_id);
                        close_socket(sockfd);  // Clean up the socket
                        break;
                    }
                }
                
                // Connection still alive, update heartbeat
                update_storage_server_heartbeat(ss_id);
                
                sleep(5);  // Check every 5 seconds
            }
        } else {
            send_error(sockfd, ERR_INTERNAL_SERVER_ERROR);
            close_socket(sockfd);
            return NULL;
        }
    }
    
    return NULL;
}

void* handle_client(void* arg) {
    int client_fd = *(int*)arg;
    free(arg);
    
    char client_ip[16];
    uint16_t client_port = 0;
    
    // Receive client registration
    MessageHeader header;
    ClientRegisterMsg client_msg;
    
    if (receive_message(client_fd, &header, &client_msg, sizeof(client_msg)) < 0) {
        log_message(LOG_LEVEL_ERROR, "Failed to receive client registration");
        close_socket(client_fd);
        return NULL;
    }
    
    if (header.type == MSG_CLIENT_REGISTER) {
        ClientInfo* client_info = (ClientInfo*)malloc(sizeof(ClientInfo));
        client_info->sockfd = client_fd;
        strncpy(client_info->username, client_msg.username, MAX_USERNAME_LEN - 1);
        strncpy(client_info->ip, client_msg.client_ip, 15);
        client_info->port = client_msg.nm_port;
        
        send_success(client_fd);
        log_message(LOG_LEVEL_INFO, "Client %s registered from %s", 
                   client_msg.username, client_msg.client_ip);
        printf("Client '%s' connected from %s\n", client_msg.username, client_msg.client_ip);
        
        // Handle client commands
        handle_client_connection(client_info);
    }
    
    return NULL;
}

void nm_server_run() {
    pthread_t thread;
    
    // Main server loop
    while (running) {
        fd_set read_fds;
        FD_ZERO(&read_fds);
        FD_SET(server_socket, &read_fds);
        FD_SET(ss_socket, &read_fds);
        
        int max_fd = (server_socket > ss_socket) ? server_socket : ss_socket;
        
        struct timeval tv;
        tv.tv_sec = 1;
        tv.tv_usec = 0;
        
        int activity = select(max_fd + 1, &read_fds, NULL, NULL, &tv);
        
        if (activity < 0) {
            continue;
        }
        
        // Check for client connections
        if (FD_ISSET(server_socket, &read_fds)) {
            int* client_fd = (int*)malloc(sizeof(int));
            *client_fd = accept_client_connection(server_socket, NULL, NULL);
            
            if (*client_fd >= 0) {
                pthread_create(&thread, NULL, handle_client, client_fd);
                pthread_detach(thread);
            } else {
                free(client_fd);
            }
        }
        
        // Check for storage server connections
        if (FD_ISSET(ss_socket, &read_fds)) {
            int* ss_fd = (int*)malloc(sizeof(int));
            *ss_fd = accept_client_connection(ss_socket, NULL, NULL);
            
            if (*ss_fd >= 0) {
                pthread_create(&thread, NULL, handle_storage_server, ss_fd);
                pthread_detach(thread);
            } else {
                free(ss_fd);
            }
        }
    }
}

void nm_server_shutdown() {
    running = false;
    
    // Stop heartbeat monitor
    stop_heartbeat_monitor();
    
    if (server_socket >= 0) {
        close_socket(server_socket);
    }
    
    if (ss_socket >= 0) {
        close_socket(ss_socket);
    }
    
    if (file_cache) {
        cache_cleanup(file_cache);
    }
    
    file_manager_cleanup();
    storage_manager_cleanup();
    access_control_cleanup();
    cleanup_access_request_system(&access_queue);
    cleanup_heartbeat_monitor();
    
    log_message(LOG_LEVEL_INFO, "Name Server shutdown complete");
    printf("Name Server stopped\n");
}

AccessRequestQueue* get_access_request_queue() {
    return &access_queue;
}
