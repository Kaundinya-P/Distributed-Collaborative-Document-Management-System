#ifndef PROTOCOL_H
#define PROTOCOL_H

#include "protocol.h"
#include "errors.h"
#include <stdint.h>
#include <stddef.h>

#define MAX_FILENAME_LEN 256
#define MAX_USERNAME_LEN 64
#define MAX_COMMAND_LEN 1024
#define MAX_CONTENT_LEN 4096
#define MAX_PATH_LEN 512
#define ERR_FILE_NOT_FOUND 1

// Message types for communication between components
typedef enum {
    // Client to Name Server
    MSG_CLIENT_REGISTER,
    MSG_VIEW_FILES,
    MSG_READ_FILE,
    MSG_CREATE_FILE,
    MSG_WRITE_FILE,
    MSG_DELETE_FILE,
    MSG_INFO_FILE,
    MSG_STREAM_FILE,
    MSG_LIST_USERS,
    MSG_ADD_ACCESS,
    MSG_REMOVE_ACCESS,
    MSG_EXEC_FILE,
    MSG_UNDO_FILE,
    
    // Bonus: Folder operations
    MSG_CREATE_FOLDER,
    MSG_MOVE_FILE,
    MSG_VIEW_FOLDER,
    
    // Bonus: Checkpoint operations
    MSG_CHECKPOINT,
    MSG_VIEW_CHECKPOINT,
    MSG_REVERT_CHECKPOINT,
    MSG_LIST_CHECKPOINTS,
    
    // Bonus: Access request operations
    MSG_REQUEST_ACCESS,
    MSG_VIEW_REQUESTS,
    MSG_APPROVE_REQUEST,
    MSG_DENY_REQUEST,
    
    // Bonus: Versioning operations
    MSG_LIST_VERSIONS,
    MSG_RESTORE_VERSION,
    
    // Name Server to Storage Server
    MSG_SS_REGISTER,
    MSG_SS_CREATE_FILE,
    MSG_SS_DELETE_FILE,
    MSG_SS_GET_CONTENT,
    MSG_SS_UPDATE_METADATA,
    MSG_SS_REPLICATE,
    MSG_SS_SYNC,
    MSG_SS_CREATE_FOLDER,
    MSG_SS_MOVE_FILE,
    
    // Storage Server to Client (direct)
    MSG_FILE_CONTENT,
    MSG_STREAM_WORD,
    MSG_WRITE_REQUEST,
    MSG_WRITE_UPDATE,
    MSG_WRITE_COMPLETE,
    
    // Responses
    MSG_RESPONSE_SUCCESS,
    MSG_RESPONSE_ERROR,
    MSG_RESPONSE_DATA,
    MSG_SS_INFO,
    MSG_STOP
} MessageType;

// Access types
typedef enum {
    ACCESS_NONE = 0,
    ACCESS_READ = 1,
    ACCESS_WRITE = 2,
    ACCESS_READ_WRITE = 3
} AccessType;

// Message header structure
typedef struct {
    MessageType type;
    uint32_t length;
    uint32_t error_code;
} MessageHeader;

// Client registration message
typedef struct {
    char username[MAX_USERNAME_LEN];
    char client_ip[16];
    uint16_t nm_port;
    uint16_t ss_port;
} ClientRegisterMsg;

// Storage Server registration message
typedef struct {
    int ss_id;              // Storage Server ID requested by SS
    char ss_ip[16];
    uint16_t nm_port;
    uint16_t client_port;
    uint32_t num_files;
    // Followed by list of file paths
} SSRegisterMsg;

// File operation message
typedef struct {
    char username[MAX_USERNAME_LEN];
    char filename[MAX_FILENAME_LEN];
    uint32_t sentence_index;
    uint32_t word_index;
    char content[MAX_CONTENT_LEN];
} FileOpMsg;

// Storage Server info response
typedef struct {
    char ss_ip[16];
    uint16_t client_port;
} SSInfoMsg;

// Folder operation message
typedef struct {
    char username[MAX_USERNAME_LEN];
    char path[MAX_PATH_LEN];
    char dest_path[MAX_PATH_LEN];  // for MOVE
} FolderOpMsg;

// Checkpoint operation message
typedef struct {
    char username[MAX_USERNAME_LEN];
    char filename[MAX_FILENAME_LEN];
    char checkpoint_name[128];
    uint64_t timestamp;
} CheckpointMsg;

// Access request message
typedef struct {
    char username[MAX_USERNAME_LEN];
    char filename[MAX_FILENAME_LEN];
    char owner[MAX_USERNAME_LEN];
    AccessType requested_access;
    uint64_t request_id;
    uint64_t timestamp;
} AccessRequestMsg;

// Version info message
typedef struct {
    char username[MAX_USERNAME_LEN];
    char filename[MAX_FILENAME_LEN];
    uint32_t version_number;
    uint64_t timestamp;
    char description[256];
} VersionMsg;

// Checkpoint list structures (for responses)
#define MAX_CHECKPOINT_NAME 128
#define MAX_CHECKPOINTS_PER_FILE 50

typedef struct {
    char name[MAX_CHECKPOINT_NAME];
    uint64_t timestamp;
    char filepath[512];
} Checkpoint;

typedef struct {
    char filename[256];
    int count;
    Checkpoint checkpoints[MAX_CHECKPOINTS_PER_FILE];
} CheckpointList;

// Version list structures (for responses)
#define MAX_VERSION_DESCRIPTION 256
#define MAX_VERSIONS_PER_FILE 100

typedef struct {
    uint32_t version_number;
    uint64_t timestamp;
    char username[64];
    char description[MAX_VERSION_DESCRIPTION];
    char filepath[512];
    size_t file_size;
} Version;

typedef struct {
    char filename[256];
    int count;
    Version versions[MAX_VERSIONS_PER_FILE];
} VersionList;

// Function prototypes
int send_message(int sockfd, MessageType type, const void* data, uint32_t length);
int receive_message(int sockfd, MessageHeader* header, void* data, uint32_t max_length);
int send_error(int sockfd, uint32_t error_code);
int send_success(int sockfd);

#endif // PROTOCOL_H
