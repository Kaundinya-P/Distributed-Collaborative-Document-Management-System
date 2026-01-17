#include "ss_interface.h"
#include "../common/network.h"
#include "../common/logging.h"
#include "../common/errors.h"
#include "ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>

int ss_connect(const char* ip, uint16_t port) {
    return connect_to_server(ip, port);
}

int ss_read_file(int ss_socket, const char* filename) {
    FileOpMsg msg;
    memset(&msg, 0, sizeof(msg));
    strncpy(msg.filename, filename, MAX_FILENAME_LEN - 1);
    
    if (send_message(ss_socket, MSG_READ_FILE, &msg, sizeof(msg)) < 0) {
        print_error_msg("Failed to send read request");
        return -1;
    }
    
    MessageHeader response;
    char buffer[65536];
    
    if (receive_message(ss_socket, &response, buffer, sizeof(buffer) - 1) < 0) {
        print_error_msg("Failed to receive file content");
        return -1;
    }
    
    // Null-terminate the received content
    buffer[response.length] = '\0';
    
    if (response.type == MSG_RESPONSE_ERROR) {
        print_error_msg(get_error_message(response.error_code));
        return -1;
    }
    
    if (response.type == MSG_FILE_CONTENT) {
        printf("\n--- File: %s ---\n", filename);
        printf("%s\n", buffer);
        printf("--- End of file ---\n\n");
        return 0;
    }
    
    return -1;
}

int ss_stream_file(int ss_socket, const char* filename) {
    FileOpMsg msg;
    memset(&msg, 0, sizeof(msg));
    strncpy(msg.filename, filename, MAX_FILENAME_LEN - 1);
    
    if (send_message(ss_socket, MSG_STREAM_FILE, &msg, sizeof(msg)) < 0) {
        print_error_msg("Failed to send stream request");
        return -1;
    }
    
    printf("\n--- Streaming: %s ---\n", filename);
    
    while (1) {
        MessageHeader response;
        char word[256];
        
        if (receive_message(ss_socket, &response, word, sizeof(word)) < 0) {
            print_error_msg("\nStorage server disconnected during streaming");
            return -1;
        }
        
        if (response.type == MSG_STOP) {
            break;
        }
        
        if (response.type == MSG_STREAM_WORD) {
            printf("%s ", word);
            fflush(stdout);
        }
    }
    
    printf("\n--- End of stream ---\n\n");
    return 0;
}

int ss_write_file(int ss_socket, const char* filename, int sentence_index,
                  const char* username) {
    FileOpMsg msg;
    memset(&msg, 0, sizeof(msg));
    strncpy(msg.filename, filename, MAX_FILENAME_LEN - 1);
    strncpy(msg.username, username, MAX_USERNAME_LEN - 1);
    msg.sentence_index = sentence_index;
    
    // Request write lock
    if (send_message(ss_socket, MSG_WRITE_REQUEST, &msg, sizeof(msg)) < 0) {
        print_error_msg("Failed to send write request");
        return -1;
    }
    
    MessageHeader response;
    if (receive_message(ss_socket, &response, NULL, 0) < 0) {
        print_error_msg("Failed to receive write response");
        return -1;
    }
    
    if (response.type == MSG_RESPONSE_ERROR) {
        print_error_msg(get_error_message(response.error_code));
        return -1;
    }
    
    printf("\nEnter word updates in format: <word_index> <content>\n");
    printf("Type 'ETIRW' on a new line when done:\n");
    printf("Note: word_index is 1-based (1=before first word). Use index beyond last word to append.\n\n");
    
    char line[1024];
    
    while (1) {
        printf("> ");
        if (!fgets(line, sizeof(line), stdin)) {
            break;
        }
        
        // Remove newline
        line[strcspn(line, "\n")] = 0;
        
        if (strcasecmp(line, "ETIRW") == 0) {
            break;
        }
        
        // Parse "<word_index> <content>"
        char* space = strchr(line, ' ');
        if (!space) {
            printf("Invalid format. Use: <word_index> <content>\n");
            continue;
        }
        
        *space = '\0';
        int word_index = atoi(line);
        char* content = space + 1;
        
        // Send individual word update
        memset(&msg, 0, sizeof(msg));
        strncpy(msg.filename, filename, MAX_FILENAME_LEN - 1);
        strncpy(msg.username, username, MAX_USERNAME_LEN - 1);
        msg.sentence_index = sentence_index;
        msg.word_index = word_index;
        strncpy(msg.content, content, MAX_CONTENT_LEN - 1);
        
        send_message(ss_socket, MSG_WRITE_UPDATE, &msg, sizeof(msg));
    }
    
    // Send write complete signal
    memset(&msg, 0, sizeof(msg));
    strncpy(msg.filename, filename, MAX_FILENAME_LEN - 1);
    strncpy(msg.username, username, MAX_USERNAME_LEN - 1);
    msg.sentence_index = sentence_index;
    send_message(ss_socket, MSG_WRITE_COMPLETE, &msg, sizeof(msg));
    
    if (receive_message(ss_socket, &response, NULL, 0) >= 0) {
        if (response.type == MSG_RESPONSE_SUCCESS) {
            print_success_msg("Write successful!");
            return 0;
        } else if (response.type == MSG_RESPONSE_ERROR) {
            print_error_msg(get_error_message(response.error_code));
        }
    }
    
    return -1;
}

int ss_undo_file(int ss_socket, const char* filename, const char* username) {
    FileOpMsg msg;
    memset(&msg, 0, sizeof(msg));
    strncpy(msg.filename, filename, MAX_FILENAME_LEN - 1);
    strncpy(msg.username, username, MAX_USERNAME_LEN - 1);
    
    if (send_message(ss_socket, MSG_UNDO_FILE, &msg, sizeof(msg)) < 0) {
        print_error_msg("Failed to send undo request");
        return -1;
    }
    
    MessageHeader response;
    if (receive_message(ss_socket, &response, NULL, 0) < 0) {
        print_error_msg("Failed to receive undo response");
        return -1;
    }
    
    if (response.type == MSG_RESPONSE_ERROR) {
        print_error_msg(get_error_message(response.error_code));
        return -1;
    }
    
    print_success_msg("Undo successful!");
    return 0;
}

// BONUS: Checkpoint operations
int ss_create_checkpoint(int ss_socket, const char* filename, const char* checkpoint_name, const char* username) {
    CheckpointMsg msg;
    memset(&msg, 0, sizeof(msg));
    strncpy(msg.filename, filename, MAX_FILENAME_LEN - 1);
    strncpy(msg.checkpoint_name, checkpoint_name, sizeof(msg.checkpoint_name) - 1);
    strncpy(msg.username, username, MAX_USERNAME_LEN - 1);
    msg.timestamp = time(NULL);
    
    if (send_message(ss_socket, MSG_CHECKPOINT, &msg, sizeof(msg)) < 0) {
        print_error_msg("Failed to send checkpoint request");
        return -1;
    }
    
    MessageHeader response;
    if (receive_message(ss_socket, &response, NULL, 0) < 0) {
        print_error_msg("Failed to receive checkpoint response");
        return -1;
    }
    
    if (response.type == MSG_RESPONSE_ERROR) {
        print_error_msg("Failed to create checkpoint");
        return -1;
    }
    
    printf("Checkpoint '%s' created successfully!\n", checkpoint_name);
    return 0;
}

int ss_view_checkpoint(int ss_socket, const char* filename, const char* checkpoint_name) {
    CheckpointMsg msg;
    memset(&msg, 0, sizeof(msg));
    strncpy(msg.filename, filename, MAX_FILENAME_LEN - 1);
    strncpy(msg.checkpoint_name, checkpoint_name, sizeof(msg.checkpoint_name) - 1);
    
    if (send_message(ss_socket, MSG_VIEW_CHECKPOINT, &msg, sizeof(msg)) < 0) {
        print_error_msg("Failed to send view checkpoint request");
        return -1;
    }
    
    MessageHeader response;
    char buffer[MAX_CONTENT_LEN];
    
    if (receive_message(ss_socket, &response, buffer, sizeof(buffer) - 1) < 0) {
        print_error_msg("Failed to receive checkpoint content");
        return -1;
    }
    
    if (response.type == MSG_RESPONSE_ERROR) {
        print_error_msg("Checkpoint not found");
        return -1;
    }
    
    buffer[response.length] = '\0';
    printf("\n=== Checkpoint '%s' for %s ===\n%s\n", checkpoint_name, filename, buffer);
    return 0;
}

int ss_revert_checkpoint(int ss_socket, const char* filename, const char* checkpoint_name, const char* username) {
    CheckpointMsg msg;
    memset(&msg, 0, sizeof(msg));
    strncpy(msg.filename, filename, MAX_FILENAME_LEN - 1);
    strncpy(msg.checkpoint_name, checkpoint_name, sizeof(msg.checkpoint_name) - 1);
    strncpy(msg.username, username, MAX_USERNAME_LEN - 1);
    
    if (send_message(ss_socket, MSG_REVERT_CHECKPOINT, &msg, sizeof(msg)) < 0) {
        print_error_msg("Failed to send revert request");
        return -1;
    }
    
    MessageHeader response;
    if (receive_message(ss_socket, &response, NULL, 0) < 0) {
        print_error_msg("Failed to receive revert response");
        return -1;
    }
    
    if (response.type == MSG_RESPONSE_ERROR) {
        print_error_msg("Failed to revert to checkpoint");
        return -1;
    }
    
    printf("File '%s' reverted to checkpoint '%s'!\n", filename, checkpoint_name);
    return 0;
}

int ss_list_checkpoints(int ss_socket, const char* filename) {
    FileOpMsg msg;
    memset(&msg, 0, sizeof(msg));
    strncpy(msg.filename, filename, MAX_FILENAME_LEN - 1);
    
    if (send_message(ss_socket, MSG_LIST_CHECKPOINTS, &msg, sizeof(msg)) < 0) {
        print_error_msg("Failed to send list checkpoints request");
        return -1;
    }
    
    MessageHeader response;
    CheckpointList list;
    
    if (receive_message(ss_socket, &response, &list, sizeof(list)) < 0) {
        print_error_msg("Failed to receive checkpoint list");
        return -1;
    }
    
    if (response.type == MSG_RESPONSE_ERROR || list.count == 0) {
        printf("No checkpoints found for '%s'\n", filename);
        return 0;
    }
    
    printf("\n=== Checkpoints for %s ===\n", filename);
    for (int i = 0; i < list.count; i++) {
        time_t ts = list.checkpoints[i].timestamp;
        char time_str[64];
        strftime(time_str, sizeof(time_str), "%Y-%m-%d %H:%M:%S", localtime(&ts));
        printf("  %s (created: %s)\n", list.checkpoints[i].name, time_str);
    }
    printf("\n");
    return 0;
}

// BONUS: Version operations
int ss_list_versions(int ss_socket, const char* filename) {
    FileOpMsg msg;
    memset(&msg, 0, sizeof(msg));
    strncpy(msg.filename, filename, MAX_FILENAME_LEN - 1);
    
    if (send_message(ss_socket, MSG_LIST_VERSIONS, &msg, sizeof(msg)) < 0) {
        print_error_msg("Failed to send list versions request");
        return -1;
    }
    
    MessageHeader response;
    VersionList list;
    
    if (receive_message(ss_socket, &response, &list, sizeof(list)) < 0) {
        print_error_msg("Failed to receive version list");
        return -1;
    }
    
    if (response.type == MSG_RESPONSE_ERROR || list.count == 0) {
        printf("No versions found for '%s'\n", filename);
        return 0;
    }
    
    printf("\n=== Versions for %s ===\n", filename);
    for (int i = 0; i < list.count; i++) {
        time_t ts = list.versions[i].timestamp;
        char time_str[64];
        strftime(time_str, sizeof(time_str), "%Y-%m-%d %H:%M:%S", localtime(&ts));
        printf("  Version %u: %s (%s, %lu bytes)\n    %s\n", 
               list.versions[i].version_number,
               list.versions[i].username,
               time_str,
               (unsigned long)list.versions[i].file_size,
               list.versions[i].description);
    }
    printf("\n");
    return 0;
}

int ss_restore_version(int ss_socket, const char* filename, uint32_t version_number, const char* username) {
    VersionMsg msg;
    memset(&msg, 0, sizeof(msg));
    strncpy(msg.filename, filename, MAX_FILENAME_LEN - 1);
    strncpy(msg.username, username, MAX_USERNAME_LEN - 1);
    msg.version_number = version_number;
    
    if (send_message(ss_socket, MSG_RESTORE_VERSION, &msg, sizeof(msg)) < 0) {
        print_error_msg("Failed to send restore request");
        return -1;
    }
    
    MessageHeader response;
    if (receive_message(ss_socket, &response, NULL, 0) < 0) {
        print_error_msg("Failed to receive restore response");
        return -1;
    }
    
    if (response.type == MSG_RESPONSE_ERROR) {
        print_error_msg("Failed to restore version");
        return -1;
    }
    
    printf("File '%s' restored to version %u!\n", filename, version_number);
    return 0;
}
