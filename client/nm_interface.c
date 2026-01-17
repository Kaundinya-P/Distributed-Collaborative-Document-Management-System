#include "nm_interface.h"
#include "../common/network.h"
#include "../common/logging.h"
#include "../common/errors.h"
#include "ui.h"
#include <string.h>
#include <stdio.h>

int nm_register(int nm_socket, const char* username) {
    ClientRegisterMsg reg_msg;
    strncpy(reg_msg.username, username, MAX_USERNAME_LEN - 1);
    // Client IP will be determined by Name Server from socket (for logging only)
    strncpy(reg_msg.client_ip, "0.0.0.0", 15);
    reg_msg.nm_port = 0;
    reg_msg.ss_port = 0;
    
    if (send_message(nm_socket, MSG_CLIENT_REGISTER, &reg_msg, sizeof(reg_msg)) < 0) {
        return -1;
    }
    
    MessageHeader response;
    if (receive_message(nm_socket, &response, NULL, 0) < 0) {
        return -1;
    }
    
    return (response.type == MSG_RESPONSE_SUCCESS) ? 0 : -1;
}

int nm_execute_command(int nm_socket, ParsedCommand* cmd, const char* username,
                       SSInfoMsg* ss_info) {
    FileOpMsg msg;
    memset(&msg, 0, sizeof(msg));
    
    strncpy(msg.username, username, MAX_USERNAME_LEN - 1);
    strncpy(msg.filename, cmd->filename, MAX_FILENAME_LEN - 1);
    msg.sentence_index = cmd->sentence_index;
    msg.word_index = cmd->word_index;
    strncpy(msg.content, cmd->content, MAX_CONTENT_LEN - 1);
    
    MessageType msg_type;
    
    switch (cmd->type) {
        case CMD_VIEW:
            msg_type = MSG_VIEW_FILES;
            msg.word_index = cmd->flags;  // Pass VIEW flags via word_index
            break;
        case CMD_READ:
            msg_type = MSG_READ_FILE;
            break;
        case CMD_CREATE:
            msg_type = MSG_CREATE_FILE;
            break;
        case CMD_WRITE:
            msg_type = MSG_WRITE_FILE;
            break;
        case CMD_DELETE:
            msg_type = MSG_DELETE_FILE;
            break;
        case CMD_INFO:
            msg_type = MSG_INFO_FILE;
            break;
        case CMD_STREAM:
            msg_type = MSG_STREAM_FILE;
            break;
        case CMD_LIST:
            msg_type = MSG_LIST_USERS;
            break;
        case CMD_ADDACCESS:
            msg_type = MSG_ADD_ACCESS;
            msg.sentence_index = cmd->flags; // Access type
            strncpy(msg.content, cmd->username, sizeof(msg.content) - 1);
            break;
        case CMD_REMACCESS:
            msg_type = MSG_REMOVE_ACCESS;
            strncpy(msg.content, cmd->username, sizeof(msg.content) - 1);
            break;
        case CMD_EXEC:
            msg_type = MSG_EXEC_FILE;
            break;
        case CMD_UNDO:
            msg_type = MSG_UNDO_FILE;
            break;
        // BONUS: Access request commands (handled via NM)
        case CMD_REQUESTACCESS:
            msg_type = MSG_REQUEST_ACCESS;
            msg.sentence_index = cmd->access_type; // Access type (READ or WRITE)
            break;
        case CMD_VIEWREQUESTS:
            msg_type = MSG_VIEW_REQUESTS;
            break;
        case CMD_APPROVE:
            msg_type = MSG_APPROVE_REQUEST;
            msg.word_index = (int)(cmd->request_id & 0xFFFFFFFF); // Pack request_id
            msg.sentence_index = (int)((cmd->request_id >> 32) & 0xFFFFFFFF);
            break;
        case CMD_DENY:
            msg_type = MSG_DENY_REQUEST;
            msg.word_index = (int)(cmd->request_id & 0xFFFFFFFF); // Pack request_id
            msg.sentence_index = (int)((cmd->request_id >> 32) & 0xFFFFFFFF);
            break;
        // BONUS: Folder commands
        case CMD_CREATEFOLDER:
            msg_type = MSG_CREATE_FOLDER;
            // folder_path is in cmd->folder_path, copy to filename field
            strncpy(msg.filename, cmd->folder_path, MAX_FILENAME_LEN - 1);
            break;
        case CMD_MOVE:
            msg_type = MSG_MOVE_FILE;
            // Source file in filename, dest folder in content
            strncpy(msg.content, cmd->dest_path, MAX_CONTENT_LEN - 1);
            break;
        case CMD_VIEWFOLDER:
            msg_type = MSG_VIEW_FOLDER;
            // folder_path is in cmd->folder_path
            strncpy(msg.filename, cmd->folder_path, MAX_FILENAME_LEN - 1);
            break;
        // BONUS: These commands are handled directly by SS
        case CMD_CHECKPOINT:
        case CMD_VIEWCHECKPOINT:
        case CMD_REVERT:
        case CMD_LISTCHECKPOINTS:
        case CMD_VERSION:
        case CMD_RESTORE:
            // These need to get SS info first
            msg_type = MSG_INFO_FILE; // Just to get SS info
            break;
        default:
            return -1;
    }
    
    if (send_message(nm_socket, msg_type, &msg, sizeof(msg)) < 0) {
        print_error_msg("Failed to send command to Name Server");
        return -1;
    }
    
    MessageHeader response;
    char buffer[8192];
    // Set a receive timeout so the client doesn't block indefinitely
    set_socket_timeout(nm_socket, 5); // 5 seconds

    if (receive_message(nm_socket, &response, buffer, sizeof(buffer)) < 0) {
        print_error_msg("Failed to receive response from Name Server");
        return -1;
    }
    
    if (response.type == MSG_RESPONSE_ERROR) {
        print_error_msg(get_error_message(response.error_code));
        return -1;
    }
    
    if (response.type == MSG_SS_INFO) {
        // Storage Server info returned for direct communication
        memcpy(ss_info, buffer, sizeof(SSInfoMsg));
        return 1; // Indicates SS info received
    }
    
    if (response.type == MSG_RESPONSE_SUCCESS) {
        print_success_msg("Operation successful");
        return 0;
    }
    
    if (response.type == MSG_RESPONSE_DATA) {
        // Handle INFO command response
        if (cmd->type == CMD_INFO) {
            FileMetadata* metadata = (FileMetadata*)buffer;
            display_file_info(metadata);
        } else if (cmd->type == CMD_VIEW || cmd->type == CMD_LIST) {
            // VIEW and LIST return plain text data
            // Ensure buffer is null terminated before printing
            buffer[sizeof(buffer) - 1] = '\0';
            printf("%s", buffer);
        } else if (cmd->type == CMD_CHECKPOINT || cmd->type == CMD_VIEWCHECKPOINT || 
                   cmd->type == CMD_REVERT || cmd->type == CMD_LISTCHECKPOINTS ||
                   cmd->type == CMD_VERSION || cmd->type == CMD_RESTORE) {
            // Extract SS info from file metadata for checkpoint/version commands
            FileMetadata* metadata = (FileMetadata*)buffer;
            strncpy(ss_info->ss_ip, metadata->storage_server_ip, 15);
            ss_info->ss_ip[15] = '\0';
            ss_info->client_port = metadata->storage_server_port;
            return 1; // Return SS info for client to connect
        } else {
            // Generic data response
            buffer[sizeof(buffer) - 1] = '\0';
            printf("%s", buffer);
        }
        return 0;
    }
    
    return 0;
}
