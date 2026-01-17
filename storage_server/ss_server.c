#include "ss_server.h"
#include "file_ops.h"
#include "sentence_lock.h"
#include "undo_manager.h"
#include "stream_handler.h"
#include "checkpoint_manager.h"
#include "version_manager.h"
#include "../common/network.h"
#include "../common/protocol.h"
#include "../common/logging.h"
#include "../common/utils.h"
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <unistd.h>
#include <dirent.h>
#include <ctype.h>

// Structure to track active WRITE sessions
typedef struct {
    char filename[MAX_FILENAME_LEN];
    int sentence_index;
    char username[MAX_USERNAME_LEN];
    char working_content[8192];  // Current state of sentence being edited
    bool active;
} WriteSession;

#define MAX_WRITE_SESSIONS 10
static WriteSession write_sessions[MAX_WRITE_SESSIONS];
static pthread_mutex_t sessions_mutex = PTHREAD_MUTEX_INITIALIZER;

static SSConfig* server_config = NULL;
static int client_server_socket = -1;
static int nm_socket = -1;
static bool running = false;

// Helper functions for write sessions
static WriteSession* find_write_session(const char* filename, int sentence_index, const char* username) {
    pthread_mutex_lock(&sessions_mutex);
    for (int i = 0; i < MAX_WRITE_SESSIONS; i++) {
        if (write_sessions[i].active &&
            strcmp(write_sessions[i].filename, filename) == 0 &&
            write_sessions[i].sentence_index == sentence_index &&
            strcmp(write_sessions[i].username, username) == 0) {
            pthread_mutex_unlock(&sessions_mutex);
            return &write_sessions[i];
        }
    }
    pthread_mutex_unlock(&sessions_mutex);
    return NULL;
}

static WriteSession* create_write_session(const char* filename, int sentence_index, const char* username) {
    pthread_mutex_lock(&sessions_mutex);
    for (int i = 0; i < MAX_WRITE_SESSIONS; i++) {
        if (!write_sessions[i].active) {
            write_sessions[i].active = true;
            strncpy(write_sessions[i].filename, filename, MAX_FILENAME_LEN - 1);
            write_sessions[i].sentence_index = sentence_index;
            strncpy(write_sessions[i].username, username, MAX_USERNAME_LEN - 1);
            write_sessions[i].working_content[0] = '\0';
            pthread_mutex_unlock(&sessions_mutex);
            return &write_sessions[i];
        }
    }
    pthread_mutex_unlock(&sessions_mutex);
    return NULL;
}

static void close_write_session(WriteSession* session) {
    pthread_mutex_lock(&sessions_mutex);
    if (session) {
        session->active = false;
    }
    pthread_mutex_unlock(&sessions_mutex);
}

int ss_server_init(SSConfig* config) {
    server_config = config;
    
    // Set data directories for all subsystems
    file_ops_set_data_dir(config->data_dir);
    checkpoint_set_data_dir(config->data_dir);
    version_set_data_dir(config->data_dir);
    undo_set_data_dir(config->data_dir);
    stream_set_data_dir(config->data_dir);
    
    log_message(LOG_LEVEL_INFO, "Set data directory to: %s", config->data_dir);
    
    // Initialize subsystems
    if (sentence_lock_init() < 0) {
        log_message(LOG_LEVEL_ERROR, "Failed to initialize sentence lock manager");
        return -1;
    }
    
    if (undo_manager_init() < 0) {
        log_message(LOG_LEVEL_ERROR, "Failed to initialize undo manager");
        return -1;
    }
    
    // Initialize bonus features
    if (init_checkpoint_system() < 0) {
        log_message(LOG_LEVEL_ERROR, "Failed to initialize checkpoint system");
        return -1;
    }
    
    if (init_version_system() < 0) {
        log_message(LOG_LEVEL_ERROR, "Failed to initialize version system");
        return -1;
    }
    
    // Create client server socket
    client_server_socket = create_server_socket(config->client_port);
    if (client_server_socket < 0) {
        log_message(LOG_LEVEL_ERROR, "Failed to create client server socket");
        return -1;
    }
    
    running = true;
    log_message(LOG_LEVEL_INFO, "Storage Server %d initialized", config->id);
    printf("Storage Server %d running on port %d\n", config->id, config->client_port);
    
    return 0;
}

int register_with_nm(SSConfig* config) {
    nm_socket = connect_to_server(config->nm_ip, config->nm_port);
    if (nm_socket < 0) {
        log_message(LOG_LEVEL_ERROR, "Failed to connect to Name Server");
        return -1;
    }
    
    // Scan existing files first
    char files_dir[256];
    snprintf(files_dir, sizeof(files_dir), "data/storage_servers/ss%d/files", config->id);
    
    char filenames[100][MAX_FILENAME_LEN];
    int num_files = 0;
    
    DIR* dir = opendir(files_dir);
    if (dir) {
        struct dirent* entry;
        while ((entry = readdir(dir)) != NULL && num_files < 100) {
            if (entry->d_name[0] == '.') continue;
            size_t len = strlen(entry->d_name);
            if (len > 4 && strcmp(entry->d_name + len - 4, ".txt") == 0) {
                strncpy(filenames[num_files], entry->d_name, MAX_FILENAME_LEN - 1);
                num_files++;
            }
        }
        closedir(dir);
    }
    
    // Send registration message
    SSRegisterMsg reg_msg;
    reg_msg.ss_id = config->id;  // Send the requested SS ID
    // Use the Name Server's IP to infer our network interface
    // If connecting to remote NM, use that IP; if local (127.0.0.1), use 127.0.0.1
    strncpy(reg_msg.ss_ip, config->nm_ip, 15);
    reg_msg.nm_port = config->nm_port;
    reg_msg.client_port = config->client_port;
    reg_msg.num_files = num_files;
    
    // Send registration header + message
    if (send_message(nm_socket, MSG_SS_REGISTER, &reg_msg, sizeof(reg_msg)) < 0) {
        log_message(LOG_LEVEL_ERROR, "Failed to send registration");
        close_socket(nm_socket);
        return -1;
    }
    
    // Send file list if any
    if (num_files > 0) {
        for (int i = 0; i < num_files; i++) {
            if (send(nm_socket, filenames[i], MAX_FILENAME_LEN, 0) <= 0) {
                log_message(LOG_LEVEL_ERROR, "Failed to send file name: %s", filenames[i]);
            }
        }
    }
    
    // Wait for response
    MessageHeader response;
    if (receive_message(nm_socket, &response, NULL, 0) < 0) {
        log_message(LOG_LEVEL_ERROR, "Failed to receive registration response");
        close_socket(nm_socket);
        return -1;
    }
    
    log_message(LOG_LEVEL_INFO, "Received response type: %d (expected SUCCESS=%d)", 
                response.type, MSG_RESPONSE_SUCCESS);
    
    if (response.type == MSG_RESPONSE_SUCCESS) {
        log_message(LOG_LEVEL_INFO, "Successfully registered with Name Server");
        printf("Registered with Name Server at %s:%u\n", config->nm_ip, config->nm_port);
        if (num_files > 0) {
            log_message(LOG_LEVEL_INFO, "Registered %d existing files", num_files);
            printf("Registered %d existing files with Name Server\n", num_files);
        }
        return 0;
    }
    
    log_message(LOG_LEVEL_ERROR, "Registration failed with response type: %d", response.type);
    close_socket(nm_socket);
    return -1;
}

void* handle_ss_client(void* arg) {
    int client_fd = *(int*)arg;
    free(arg);
    
    char client_ip[16];
    uint16_t client_port = 0;
    
    log_message(LOG_LEVEL_INFO, "Handling client connection");
    
    while (running) {
        MessageHeader header;
        char buffer[8192];  // Large enough for FileOpMsg
        
        if (receive_message(client_fd, &header, buffer, sizeof(buffer)) < 0) {
            break;
        }
        
        printf("[DEBUG] Received message type: %d\n", header.type);
        
        FileOpMsg* msg = (FileOpMsg*)buffer;
        
        switch (header.type) {
            case MSG_READ_FILE: {
                char* content = NULL;
                size_t size = 0;
                
                if (file_read(msg->filename, &content, &size) == 0) {
                    log_message(LOG_LEVEL_INFO, "Read file %s (%zu bytes)", msg->filename, size);
                    printf("[READ] File '%s' read (%zu bytes)\n", msg->filename, size);
                    send_message(client_fd, MSG_FILE_CONTENT, content, size);
                    free(content);
                } else {
                    log_message(LOG_LEVEL_WARNING, "Read failed: file %s not found", msg->filename);
                    printf("[READ] Failed: file '%s' not found\n", msg->filename);
                    send_error(client_fd, ERR_FILE_NOT_FOUND);
                }
                break;
            }
            
            case MSG_STREAM_FILE: {
                log_message(LOG_LEVEL_INFO, "Streaming file %s", msg->filename);
                printf("[STREAM] Streaming file '%s'\n", msg->filename);
                stream_file(client_fd, msg->filename);
                break;
            }
            
            case MSG_WRITE_REQUEST: {
                // Validate sentence index exists (for non-empty files)
                int sentence_count = get_sentence_count(msg->filename);
                if (sentence_count < 0) {
                    // File doesn't exist or can't be read
                    log_message(LOG_LEVEL_WARNING, "Write request failed: file %s not found", msg->filename);
                    printf("[WRITE] Failed: file '%s' not found (user: %s)\n", msg->filename, msg->username);
                    send_error(client_fd, ERR_FILE_NOT_FOUND);
                    break;
                }
                
                // Allow writing to sentence 0 of empty file, or any existing sentence
                if (msg->sentence_index < 0 || 
                    (sentence_count > 0 && msg->sentence_index >= sentence_count)) {
                    send_error(client_fd, ERR_INVALID_OPERATION);
                    log_message(LOG_LEVEL_WARNING, "Invalid sentence index %d for file %s (has %d sentences)",
                               msg->sentence_index, msg->filename, sentence_count);
                    printf("[WRITE] Failed: invalid sentence index %d for '%s' (has %d sentences)\n",
                           msg->sentence_index, msg->filename, sentence_count);
                    break;
                }
                
                // Save undo state BEFORE acquiring lock and making changes
                // This ensures that each write operation can be undone independently
                save_undo_state(msg->filename);
                
                // Lock sentence
                if (lock_sentence(msg->filename, msg->sentence_index, msg->username) == 0) {
                    // Create write session and load initial sentence content
                    WriteSession* session = create_write_session(msg->filename, msg->sentence_index, msg->username);
                    if (session) {
                        // Load initial sentence content (empty for new/empty sentence)
                        char* sentence = NULL;
                        if (get_sentence(msg->filename, msg->sentence_index, &sentence) == 0 && sentence) {
                            strncpy(session->working_content, sentence, sizeof(session->working_content) - 1);
                            free(sentence);
                        } else {
                            session->working_content[0] = '\0';  // Empty sentence
                        }
                    }
                    
                    log_message(LOG_LEVEL_INFO, "Write lock acquired: %s sentence %d by %s",
                               msg->filename, msg->sentence_index, msg->username);
                    printf("[WRITE] Lock acquired: '%s' sentence %d by user '%s'\n",
                           msg->filename, msg->sentence_index, msg->username);
                    send_success(client_fd);
                } else {
                    log_message(LOG_LEVEL_WARNING, "Write lock failed: sentence locked");
                    printf("[WRITE] Failed: sentence %d of '%s' is locked\n",
                           msg->sentence_index, msg->filename);
                    send_error(client_fd, ERR_SENTENCE_LOCKED);
                }
                break;
            }
            
            case MSG_WRITE_UPDATE: {
                // Find active write session
                WriteSession* session = find_write_session(msg->filename, msg->sentence_index, msg->username);
                if (!session) {
                    log_message(LOG_LEVEL_WARNING, "No active write session for %s", msg->filename);
                    break;
                }
                
                // Validate word_index (1-based as per spec)
                if (msg->word_index < 0) {
                    log_message(LOG_LEVEL_WARNING, "Invalid word index %d", msg->word_index);
                    break;
                }
                
                // Parse current working content into words (split on spaces)
                char* existing_words[256];
                int existing_count = 0;
                
                if (strlen(session->working_content) > 0) {
                    char* temp = strdup(session->working_content);
                    char* token = strtok(temp, " ");
                    while (token && existing_count < 256) {
                        existing_words[existing_count++] = strdup(token);
                        token = strtok(NULL, " ");
                    }
                    free(temp);
                }
                
                // Parse new content into words (split on spaces)
                char* new_words[256];
                int new_count = 0;
                
                if (strlen(msg->content) > 0) {
                    char* temp = strdup(msg->content);
                    char* token = strtok(temp, " ");
                    while (token && new_count < 256) {
                        new_words[new_count++] = strdup(token);
                        token = strtok(NULL, " ");
                    }
                    free(temp);
                }
                
                // User provides 1-based word indices (word 1, word 2, etc.)
                // Word index 1 = insert before first word (position 0)
                // Word index N = insert before word N (position N-1)
                // Word index = word_count + 1 = append at end (valid)
                // Word index > word_count + 1 OR < 1 = INVALID (reject)
                int insert_pos = msg->word_index - 1;
                
                // Validate bounds: 1-based index must be between 1 and (existing_count + 1)
                // Position 0 to existing_count are valid (inclusive for append)
                if (msg->word_index < 1 || msg->word_index > existing_count + 1) {
                    log_message(LOG_LEVEL_WARNING, "Word index %d out of bounds for sentence with %d words (valid: 1-%d)",
                               msg->word_index, existing_count, existing_count + 1);
                    // Clean up and reject
                    for (int i = 0; i < existing_count; i++) {
                        free(existing_words[i]);
                    }
                    for (int i = 0; i < new_count; i++) {
                        free(new_words[i]);
                    }
                    break;  // Do nothing - invalid index
                }
                
                if (insert_pos < 0) insert_pos = 0;
                if (insert_pos > existing_count) insert_pos = existing_count;
                
                // Build new content: existing[0..insert_pos-1] + new_words + existing[insert_pos..]
                char new_content[8192] = {0};
                
                // Add existing words before insert position
                for (int i = 0; i < insert_pos; i++) {
                    if (strlen(new_content) > 0) strcat(new_content, " ");
                    strcat(new_content, existing_words[i]);
                }
                
                // Add new words at insert position
                for (int i = 0; i < new_count; i++) {
                    if (strlen(new_content) > 0) strcat(new_content, " ");
                    strcat(new_content, new_words[i]);
                }
                
                // Add remaining existing words after insert position
                for (int i = insert_pos; i < existing_count; i++) {
                    if (strlen(new_content) > 0) strcat(new_content, " ");
                    strcat(new_content, existing_words[i]);
                }
                
                // Clean up
                for (int i = 0; i < existing_count; i++) {
                    free(existing_words[i]);
                }
                for (int i = 0; i < new_count; i++) {
                    free(new_words[i]);
                }
                
                // Update session's working content
                strncpy(session->working_content, new_content, sizeof(session->working_content) - 1);
                
                log_message(LOG_LEVEL_INFO, "Updated word %d (1-based) in sentence %d of %s: inserted %d words",
                           msg->word_index, msg->sentence_index, msg->filename, new_count);
                break;
            }
            
            case MSG_WRITE_COMPLETE: {
                // Find active write session
                WriteSession* session = find_write_session(msg->filename, msg->sentence_index, msg->username);
                if (session) {
                    // DON'T save undo state here - it's already saved in MSG_WRITE_REQUEST
                    // Saving it here would capture intermediate states from other users' writes
                    // and cause the undo to revert multiple changes instead of just the most recent one
                    
                    // The working_content may contain sentence delimiters (., !, ?)
                    // Per spec: "The content may contain characters like period (.), exclamation mark (!),
                    // or question mark (?). The system should be able to recognise these sentence delimiters
                    // and create separate sentences accordingly."
                    // When written back, content with delimiters will create new sentences
                    // The lock remains on the original sentence index being modified
                    
                    // Write final content back to file (replacing the original sentence)
                    // This handles sentence delimiter splitting automatically
                    if (update_sentence(msg->filename, msg->sentence_index, session->working_content) == 0) {
                        log_message(LOG_LEVEL_INFO, "Completed write to %s (user: %s, sentence: %d)",
                                   msg->filename, msg->username, msg->sentence_index);
                        printf("[WRITE] User '%s' completed write to %s sentence %d\n",
                               msg->username, msg->filename, msg->sentence_index);
                        
                        // BONUS: Automatically save version after successful write
                        char desc[256];
                        snprintf(desc, sizeof(desc), "Modified sentence %d", msg->sentence_index);
                        save_version(msg->filename, msg->username, desc);
                    } else {
                        log_message(LOG_LEVEL_WARNING, "Failed to write final content to %s", msg->filename);
                    }
                    
                    // Close session
                    close_write_session(session);
                }
                
                // Unlock sentence after all updates
                unlock_sentence(msg->filename, msg->sentence_index, msg->username);
                send_success(client_fd);
                break;
            }
            
            case MSG_UNDO_FILE: {
                // Close any active write sessions for this file
                pthread_mutex_lock(&sessions_mutex);
                for (int i = 0; i < MAX_WRITE_SESSIONS; i++) {
                    if (write_sessions[i].active && 
                        strcmp(write_sessions[i].filename, msg->filename) == 0) {
                        // Unlock the sentence that was being written
                        unlock_sentence(write_sessions[i].filename, 
                                      write_sessions[i].sentence_index, 
                                      write_sessions[i].username);
                        // Close the session
                        write_sessions[i].active = 0;
                        log_message(LOG_LEVEL_INFO, "Closed write session for %s during undo", 
                                  msg->filename);
                    }
                }
                pthread_mutex_unlock(&sessions_mutex);
                
                if (perform_undo(msg->filename) == 0) {
                    log_message(LOG_LEVEL_INFO, "Undo successful: %s by %s", msg->filename, msg->username);
                    printf("[UNDO] File '%s' reverted by user '%s'\n", msg->filename, msg->username);
                    send_success(client_fd);
                } else {
                    log_message(LOG_LEVEL_WARNING, "Undo failed: %s", msg->filename);
                    printf("[UNDO] Failed: no undo state for '%s'\n", msg->filename);
                    send_error(client_fd, ERR_INVALID_OPERATION);
                }
                break;
            }
            
            // BONUS: Checkpoint handlers
            case MSG_CHECKPOINT: {
                CheckpointMsg* ckpt_msg = (CheckpointMsg*)buffer;
                if (create_checkpoint(ckpt_msg->filename, ckpt_msg->checkpoint_name, ckpt_msg->username) == 0) {
                    send_success(client_fd);
                } else {
                    send_error(client_fd, ERR_INVALID_OPERATION);
                }
                break;
            }
            
            case MSG_VIEW_CHECKPOINT: {
                CheckpointMsg* ckpt_msg = (CheckpointMsg*)buffer;
                char content[MAX_CONTENT_LEN];
                if (view_checkpoint(ckpt_msg->filename, ckpt_msg->checkpoint_name, content, sizeof(content)) == 0) {
                    send_message(client_fd, MSG_RESPONSE_DATA, content, strlen(content) + 1);
                } else {
                    send_error(client_fd, ERR_FILE_NOT_FOUND);
                }
                break;
            }
            
            case MSG_REVERT_CHECKPOINT: {
                CheckpointMsg* ckpt_msg = (CheckpointMsg*)buffer;
                if (revert_to_checkpoint(ckpt_msg->filename, ckpt_msg->checkpoint_name, ckpt_msg->username) == 0) {
                    send_success(client_fd);
                } else {
                    send_error(client_fd, ERR_FILE_NOT_FOUND);
                }
                break;
            }
            
            case MSG_LIST_CHECKPOINTS: {
                CheckpointList list;
                if (list_checkpoints(msg->filename, &list) >= 0) {
                    send_message(client_fd, MSG_RESPONSE_DATA, &list, sizeof(list));
                } else {
                    send_error(client_fd, ERR_INVALID_OPERATION);
                }
                break;
            }
            
            // BONUS: Version handlers
            case MSG_LIST_VERSIONS: {
                VersionList list;
                if (list_versions(msg->filename, &list) >= 0) {
                    send_message(client_fd, MSG_RESPONSE_DATA, &list, sizeof(list));
                } else {
                    send_error(client_fd, ERR_INVALID_OPERATION);
                }
                break;
            }
            
            case MSG_RESTORE_VERSION: {
                VersionMsg* ver_msg = (VersionMsg*)buffer;
                if (restore_version(ver_msg->filename, ver_msg->version_number, ver_msg->username) == 0) {
                    send_success(client_fd);
                } else {
                    send_error(client_fd, ERR_FILE_NOT_FOUND);
                }
                break;
            }
            
            default:
                send_error(client_fd, ERR_INVALID_COMMAND);
                break;
        }
    }
    
    close_socket(client_fd);
    return NULL;
}

void* handle_nm_commands(void* arg) {
    (void)arg;  // Unused parameter
    while (running && nm_socket >= 0) {
        MessageHeader header;
        char buffer[8192];  // Large enough for FileOpMsg
        
        if (receive_message(nm_socket, &header, buffer, sizeof(buffer)) < 0) {
            log_message(LOG_LEVEL_WARNING, "Lost connection to Name Server");
            break;
        }
        
        FileOpMsg* msg = (FileOpMsg*)buffer;
        
        switch (header.type) {
            case MSG_SS_CREATE_FILE: {
                if (file_create(msg->filename, msg->username) == 0) {
                    // If content is provided, write it to the file
                    if (msg->content[0] != '\0') {
                        char filepath[512];
                        snprintf(filepath, sizeof(filepath), "%s/files/%s", server_config->data_dir, msg->filename);
                        FILE* fp = fopen(filepath, "w");
                        if (fp) {
                            fwrite(msg->content, 1, strlen(msg->content), fp);
                            fclose(fp);
                            printf("[CREATE] File '%s' created with content (%zu bytes)\n", msg->filename, strlen(msg->content));
                        }
                    }
                    log_message(LOG_LEVEL_INFO, "Created file %s owned by %s", msg->filename, msg->username);
                    printf("[CREATE] File '%s' created by user '%s'\n", msg->filename, msg->username);
                    send_success(nm_socket);
                } else {
                    log_message(LOG_LEVEL_WARNING, "Create failed: file %s already exists", msg->filename);
                    printf("[CREATE] Failed: file '%s' already exists\n", msg->filename);
                    send_error(nm_socket, ERR_FILE_ALREADY_EXISTS);
                }
                break;
            }
            
            case MSG_SS_DELETE_FILE: {
                if (file_delete(msg->filename) == 0) {
                    log_message(LOG_LEVEL_INFO, "Deleted file %s", msg->filename);
                    printf("[DELETE] File '%s' deleted\n", msg->filename);
                    send_success(nm_socket);
                } else {
                    log_message(LOG_LEVEL_WARNING, "Delete failed: file %s not found", msg->filename);
                    printf("[DELETE] Failed: file '%s' not found\n", msg->filename);
                    send_error(nm_socket, ERR_FILE_NOT_FOUND);
                }
                break;
            }
            
            case MSG_SS_GET_CONTENT: {
                char* content = NULL;
                size_t size = 0;
                if (file_read(msg->filename, &content, &size) == 0) {
                    send_message(nm_socket, MSG_FILE_CONTENT, content, size + 1);
                    free(content);
                } else {
                    send_error(nm_socket, ERR_FILE_NOT_FOUND);
                }
                break;
            }
            
            case MSG_SS_CREATE_FOLDER: {
                if (folder_create(msg->filename) == 0) {
                    log_message(LOG_LEVEL_INFO, "Created folder %s", msg->filename);
                    printf("[CREATEFOLDER] Folder '%s' created\n", msg->filename);
                    send_success(nm_socket);
                } else {
                    log_message(LOG_LEVEL_WARNING, "Create folder failed: %s", msg->filename);
                    printf("[CREATEFOLDER] Failed: folder '%s' already exists or error\n", msg->filename);
                    send_error(nm_socket, ERR_FILE_ALREADY_EXISTS);
                }
                break;
            }
            
            case MSG_SS_MOVE_FILE: {
                // msg->filename contains source file
                // msg->content contains destination folder
                if (move_file_to_folder(msg->filename, msg->content) == 0) {
                    log_message(LOG_LEVEL_INFO, "Moved file %s to folder %s", msg->filename, msg->content);
                    printf("[MOVE] File '%s' moved to folder '%s'\n", msg->filename, msg->content);
                    send_success(nm_socket);
                } else {
                    log_message(LOG_LEVEL_WARNING, "Move failed: %s to %s", msg->filename, msg->content);
                    printf("[MOVE] Failed: file '%s' to folder '%s'\n", msg->filename, msg->content);
                    send_error(nm_socket, ERR_FILE_NOT_FOUND);
                }
                break;
            }
            
            case MSG_VIEW_FOLDER: {
                // View folder contents - list files in the folder
                char folderpath[512];
                snprintf(folderpath, sizeof(folderpath), "%s/files/%s", server_config->data_dir, msg->filename);
                
                char response[8192] = "";
                DIR* dir = opendir(folderpath);
                if (dir) {
                    struct dirent* entry;
                    while ((entry = readdir(dir)) != NULL) {
                        if (entry->d_name[0] != '.') {  // Skip hidden files
                            strcat(response, entry->d_name);
                            strcat(response, "\n");
                        }
                    }
                    closedir(dir);
                    
                    if (strlen(response) > 0) {
                        send_message(nm_socket, MSG_RESPONSE_DATA, response, strlen(response) + 1);
                    } else {
                        send_message(nm_socket, MSG_RESPONSE_DATA, "Folder is empty\n", 17);
                    }
                    log_message(LOG_LEVEL_INFO, "Viewed folder %s", msg->filename);
                    printf("[VIEWFOLDER] Folder '%s' viewed\n", msg->filename);
                } else {
                    log_message(LOG_LEVEL_WARNING, "View folder failed: %s not found", msg->filename);
                    printf("[VIEWFOLDER] Failed: folder '%s' not found\n", msg->filename);
                    send_error(nm_socket, ERR_FILE_NOT_FOUND);
                }
                break;
            }
            
            default:
                break;
        }
    }
    
    return NULL;
}

void ss_server_run() {
    pthread_t nm_thread;
    pthread_create(&nm_thread, NULL, handle_nm_commands, NULL);
    pthread_detach(nm_thread);
    
    // Main client connection loop
    while (running) {
        int* client_fd = (int*)malloc(sizeof(int));
        *client_fd = accept_client_connection(client_server_socket, NULL, NULL);
        
        if (*client_fd < 0) {
            free(client_fd);
            continue;
        }
        
        pthread_t thread;
        pthread_create(&thread, NULL, handle_ss_client, client_fd);
        pthread_detach(thread);
    }
}

void ss_server_shutdown() {
    running = false;
    
    if (client_server_socket >= 0) {
        close_socket(client_server_socket);
    }
    
    if (nm_socket >= 0) {
        close_socket(nm_socket);
    }
    
    sentence_lock_cleanup();
    undo_manager_cleanup();
    
    log_message(LOG_LEVEL_INFO, "Storage Server shutdown complete");
    printf("Storage Server stopped\n");
}
