#ifndef COMMAND_PARSER_H
#define COMMAND_PARSER_H

#include <stdint.h>

// Command types
typedef enum {
    CMD_VIEW,
    CMD_READ,
    CMD_CREATE,
    CMD_WRITE,
    CMD_DELETE,
    CMD_INFO,
    CMD_STREAM,
    CMD_LIST,
    CMD_ADDACCESS,
    CMD_REMACCESS,
    CMD_EXEC,
    CMD_UNDO,
    // Bonus: Folder commands
    CMD_CREATEFOLDER,
    CMD_MOVE,
    CMD_VIEWFOLDER,
    // Bonus: Checkpoint commands
    CMD_CHECKPOINT,
    CMD_VIEWCHECKPOINT,
    CMD_REVERT,
    CMD_LISTCHECKPOINTS,
    // Bonus: Access request commands
    CMD_REQUESTACCESS,
    CMD_VIEWREQUESTS,
    CMD_APPROVE,
    CMD_DENY,
    // Bonus: Version commands
    CMD_VERSION,
    CMD_RESTORE,
    CMD_EXIT,
    CMD_HELP,
    CMD_UNKNOWN
} CommandType;

// Parsed command structure
typedef struct {
    CommandType type;
    char filename[256];
    char username[64];
    char content[4096];
    int sentence_index;
    int word_index;
    int flags; // For VIEW command flags (-a, -l)
    // Bonus feature fields
    char folder_path[512];
    char dest_path[512];
    char checkpoint_name[128];
    uint64_t request_id;
    int version_number;
    int access_type; // For REQUESTACCESS
} ParsedCommand;

// Parse command from user input
int parse_command(const char* input, ParsedCommand* cmd);

// Display help message
void display_help();

#endif // COMMAND_PARSER_H
