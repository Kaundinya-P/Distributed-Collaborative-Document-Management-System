#include "command_parser.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <strings.h>

#define FLAG_ALL 0x01
#define FLAG_LONG 0x02

int parse_command(const char* input, ParsedCommand* cmd) {
    memset(cmd, 0, sizeof(ParsedCommand));
    
    char buffer[4096];
    strncpy(buffer, input, sizeof(buffer) - 1);
    
    char* token = strtok(buffer, " \t\n");
    if (!token) {
        cmd->type = CMD_UNKNOWN;
        return -1;
    }
    
    // Parse command type
    if (strcasecmp(token, "VIEW") == 0) {
        cmd->type = CMD_VIEW;
        token = strtok(NULL, " \t\n");
        if (token) {
            // Validate flags - only accept -a, -l, -al, -la
            if (token[0] == '-') {
                // Check each character after '-'
                for (int i = 1; token[i] != '\0'; i++) {
                    if (token[i] == 'a' || token[i] == 'A') {
                        cmd->flags |= FLAG_ALL;
                    } else if (token[i] == 'l' || token[i] == 'L') {
                        cmd->flags |= FLAG_LONG;
                    } else {
                        printf("Error: Invalid flag '%c' for VIEW. Valid flags: -a, -l, -al\n", token[i]);
                        cmd->type = CMD_UNKNOWN;
                        return -1;
                    }
                }
            } else {
                printf("Error: VIEW accepts optional flags -a, -l, -al only\n");
                cmd->type = CMD_UNKNOWN;
                return -1;
            }
        }
    }
    else if (strcasecmp(token, "READ") == 0) {
        cmd->type = CMD_READ;
        token = strtok(NULL, " \t\n");
        if (token) {
            strncpy(cmd->filename, token, sizeof(cmd->filename) - 1);
        } else {
            printf("Error: READ requires a filename. Usage: READ <filename>\n");
            cmd->type = CMD_UNKNOWN;
            return -1;
        }
    }
    else if (strcasecmp(token, "CREATE") == 0) {
        cmd->type = CMD_CREATE;
        token = strtok(NULL, " \t\n");
        if (token) {
            strncpy(cmd->filename, token, sizeof(cmd->filename) - 1);
        } else {
            printf("Error: CREATE requires a filename. Usage: CREATE <filename>\n");
            cmd->type = CMD_UNKNOWN;
            return -1;
        }
    }
    else if (strcasecmp(token, "WRITE") == 0) {
        cmd->type = CMD_WRITE;
        token = strtok(NULL, " \t\n");
        if (!token) {
            printf("Error: WRITE requires filename and sentence number. Usage: WRITE <filename> <sentence_number>\n");
            cmd->type = CMD_UNKNOWN;
            return -1;
        }
        strncpy(cmd->filename, token, sizeof(cmd->filename) - 1);
        
        token = strtok(NULL, " \t\n");
        if (!token) {
            printf("Error: WRITE requires sentence number. Usage: WRITE <filename> <sentence_number>\n");
            cmd->type = CMD_UNKNOWN;
            return -1;
        }
        cmd->sentence_index = atoi(token);
    }
    else if (strcasecmp(token, "DELETE") == 0) {
        cmd->type = CMD_DELETE;
        token = strtok(NULL, " \t\n");
        if (token) {
            strncpy(cmd->filename, token, sizeof(cmd->filename) - 1);
        } else {
            printf("Error: DELETE requires a filename. Usage: DELETE <filename>\n");
            cmd->type = CMD_UNKNOWN;
            return -1;
        }
    }
    else if (strcasecmp(token, "INFO") == 0) {
        cmd->type = CMD_INFO;
        token = strtok(NULL, " \t\n");
        if (token) {
            strncpy(cmd->filename, token, sizeof(cmd->filename) - 1);
        } else {
            printf("Error: INFO requires a filename. Usage: INFO <filename>\n");
            cmd->type = CMD_UNKNOWN;
            return -1;
        }
    }
    else if (strcasecmp(token, "STREAM") == 0) {
        cmd->type = CMD_STREAM;
        token = strtok(NULL, " \t\n");
        if (token) {
            strncpy(cmd->filename, token, sizeof(cmd->filename) - 1);
        } else {
            printf("Error: STREAM requires a filename. Usage: STREAM <filename>\n");
            cmd->type = CMD_UNKNOWN;
            return -1;
        }
    }
    else if (strcasecmp(token, "LIST") == 0) {
        cmd->type = CMD_LIST;
    }
    else if (strcasecmp(token, "ADDACCESS") == 0) {
        cmd->type = CMD_ADDACCESS;
        token = strtok(NULL, " \t\n");
        if (!token || token[0] != '-' || (token[1] != 'R' && token[1] != 'W' && token[1] != 'r' && token[1] != 'w')) {
            printf("Error: ADDACCESS requires -R or -W flag. Usage: ADDACCESS -R <filename> <username> OR ADDACCESS -W <filename> <username>\n");
            cmd->type = CMD_UNKNOWN;
            return -1;
        }
        cmd->flags = (token[1] == 'W' || token[1] == 'w') ? 2 : 1;
        
        token = strtok(NULL, " \t\n");
        if (!token) {
            printf("Error: ADDACCESS requires filename. Usage: ADDACCESS -R/-W <filename> <username>\n");
            cmd->type = CMD_UNKNOWN;
            return -1;
        }
        strncpy(cmd->filename, token, sizeof(cmd->filename) - 1);
        
        token = strtok(NULL, " \t\n");
        if (!token) {
            printf("Error: ADDACCESS requires username. Usage: ADDACCESS -R/-W <filename> <username>\n");
            cmd->type = CMD_UNKNOWN;
            return -1;
        }
        strncpy(cmd->username, token, sizeof(cmd->username) - 1);
    }
    else if (strcasecmp(token, "REMACCESS") == 0) {
        cmd->type = CMD_REMACCESS;
        token = strtok(NULL, " \t\n");
        if (!token) {
            printf("Error: REMACCESS requires filename. Usage: REMACCESS <filename> <username>\n");
            cmd->type = CMD_UNKNOWN;
            return -1;
        }
        strncpy(cmd->filename, token, sizeof(cmd->filename) - 1);
        
        token = strtok(NULL, " \t\n");
        if (!token) {
            printf("Error: REMACCESS requires username. Usage: REMACCESS <filename> <username>\n");
            cmd->type = CMD_UNKNOWN;
            return -1;
        }
        strncpy(cmd->username, token, sizeof(cmd->username) - 1);
    }
    else if (strcasecmp(token, "EXEC") == 0) {
        cmd->type = CMD_EXEC;
        token = strtok(NULL, " \t\n");
        if (token) {
            strncpy(cmd->filename, token, sizeof(cmd->filename) - 1);
        } else {
            printf("Error: EXEC requires a filename. Usage: EXEC <filename>\n");
            cmd->type = CMD_UNKNOWN;
            return -1;
        }
    }
    else if (strcasecmp(token, "UNDO") == 0) {
        cmd->type = CMD_UNDO;
        token = strtok(NULL, " \t\n");
        if (token) {
            strncpy(cmd->filename, token, sizeof(cmd->filename) - 1);
        } else {
            printf("Error: UNDO requires a filename. Usage: UNDO <filename>\n");
            cmd->type = CMD_UNKNOWN;
            return -1;
        }
    }
    // Bonus: Folder commands
    else if (strcasecmp(token, "CREATEFOLDER") == 0) {
        cmd->type = CMD_CREATEFOLDER;
        token = strtok(NULL, " \t\n");
        if (token) {
            strncpy(cmd->folder_path, token, sizeof(cmd->folder_path) - 1);
        } else {
            printf("Error: CREATEFOLDER requires a path. Usage: CREATEFOLDER <path>\n");
            cmd->type = CMD_UNKNOWN;
            return -1;
        }
    }
    else if (strcasecmp(token, "MOVE") == 0) {
        cmd->type = CMD_MOVE;
        token = strtok(NULL, " \t\n");
        if (!token) {
            printf("Error: MOVE requires source and destination. Usage: MOVE <source> <destination>\n");
            cmd->type = CMD_UNKNOWN;
            return -1;
        }
        strncpy(cmd->filename, token, sizeof(cmd->filename) - 1);
        
        token = strtok(NULL, " \t\n");
        if (!token) {
            printf("Error: MOVE requires destination. Usage: MOVE <source> <destination>\n");
            cmd->type = CMD_UNKNOWN;
            return -1;
        }
        strncpy(cmd->dest_path, token, sizeof(cmd->dest_path) - 1);
    }
    else if (strcasecmp(token, "VIEWFOLDER") == 0) {
        cmd->type = CMD_VIEWFOLDER;
        token = strtok(NULL, " \t\n");
        if (token) {
            strncpy(cmd->folder_path, token, sizeof(cmd->folder_path) - 1);
        } else {
            strcpy(cmd->folder_path, "/");  // Default to root
        }
    }
    // Bonus: Checkpoint commands
    else if (strcasecmp(token, "CHECKPOINT") == 0) {
        cmd->type = CMD_CHECKPOINT;
        token = strtok(NULL, " \t\n");
        if (!token) {
            printf("Error: CHECKPOINT requires filename. Usage: CHECKPOINT <filename> <checkpoint_name>\n");
            cmd->type = CMD_UNKNOWN;
            return -1;
        }
        strncpy(cmd->filename, token, sizeof(cmd->filename) - 1);
        
        token = strtok(NULL, " \t\n");
        if (!token) {
            printf("Error: CHECKPOINT requires checkpoint name. Usage: CHECKPOINT <filename> <checkpoint_name>\n");
            cmd->type = CMD_UNKNOWN;
            return -1;
        }
        strncpy(cmd->checkpoint_name, token, sizeof(cmd->checkpoint_name) - 1);
    }
    else if (strcasecmp(token, "VIEWCHECKPOINT") == 0) {
        cmd->type = CMD_VIEWCHECKPOINT;
        token = strtok(NULL, " \t\n");
        if (!token) {
            printf("Error: VIEWCHECKPOINT requires filename. Usage: VIEWCHECKPOINT <filename> <checkpoint_name>\n");
            cmd->type = CMD_UNKNOWN;
            return -1;
        }
        strncpy(cmd->filename, token, sizeof(cmd->filename) - 1);
        
        token = strtok(NULL, " \t\n");
        if (!token) {
            printf("Error: VIEWCHECKPOINT requires checkpoint name. Usage: VIEWCHECKPOINT <filename> <checkpoint_name>\n");
            cmd->type = CMD_UNKNOWN;
            return -1;
        }
        strncpy(cmd->checkpoint_name, token, sizeof(cmd->checkpoint_name) - 1);
    }
    else if (strcasecmp(token, "REVERT") == 0) {
        cmd->type = CMD_REVERT;
        token = strtok(NULL, " \t\n");
        if (!token) {
            printf("Error: REVERT requires filename. Usage: REVERT <filename> <checkpoint_name>\n");
            cmd->type = CMD_UNKNOWN;
            return -1;
        }
        strncpy(cmd->filename, token, sizeof(cmd->filename) - 1);
        
        token = strtok(NULL, " \t\n");
        if (!token) {
            printf("Error: REVERT requires checkpoint name. Usage: REVERT <filename> <checkpoint_name>\n");
            cmd->type = CMD_UNKNOWN;
            return -1;
        }
        strncpy(cmd->checkpoint_name, token, sizeof(cmd->checkpoint_name) - 1);
    }
    else if (strcasecmp(token, "LISTCHECKPOINTS") == 0) {
        cmd->type = CMD_LISTCHECKPOINTS;
        token = strtok(NULL, " \t\n");
        if (token) {
            strncpy(cmd->filename, token, sizeof(cmd->filename) - 1);
        } else {
            printf("Error: LISTCHECKPOINTS requires filename. Usage: LISTCHECKPOINTS <filename>\n");
            cmd->type = CMD_UNKNOWN;
            return -1;
        }
    }
    // Bonus: Access request commands
    else if (strcasecmp(token, "REQUESTACCESS") == 0) {
        cmd->type = CMD_REQUESTACCESS;
        token = strtok(NULL, " \t\n");
        if (!token || token[0] != '-' || (token[1] != 'R' && token[1] != 'W' && token[1] != 'r' && token[1] != 'w')) {
            printf("Error: REQUESTACCESS requires -R or -W flag. Usage: REQUESTACCESS -R/-W <filename>\n");
            cmd->type = CMD_UNKNOWN;
            return -1;
        }
        cmd->access_type = (token[1] == 'W' || token[1] == 'w') ? 2 : 1;
        
        token = strtok(NULL, " \t\n");
        if (!token) {
            printf("Error: REQUESTACCESS requires filename. Usage: REQUESTACCESS -R/-W <filename>\n");
            cmd->type = CMD_UNKNOWN;
            return -1;
        }
        strncpy(cmd->filename, token, sizeof(cmd->filename) - 1);
    }
    else if (strcasecmp(token, "VIEWREQUESTS") == 0) {
        cmd->type = CMD_VIEWREQUESTS;
    }
    else if (strcasecmp(token, "APPROVE") == 0) {
        cmd->type = CMD_APPROVE;
        token = strtok(NULL, " \t\n");
        if (token) {
            cmd->request_id = strtoull(token, NULL, 10);
        } else {
            printf("Error: APPROVE requires request ID. Usage: APPROVE <request_id>\n");
            cmd->type = CMD_UNKNOWN;
            return -1;
        }
    }
    else if (strcasecmp(token, "DENY") == 0) {
        cmd->type = CMD_DENY;
        token = strtok(NULL, " \t\n");
        if (token) {
            cmd->request_id = strtoull(token, NULL, 10);
        } else {
            printf("Error: DENY requires request ID. Usage: DENY <request_id>\n");
            cmd->type = CMD_UNKNOWN;
            return -1;
        }
    }
    // Bonus: Version commands
    else if (strcasecmp(token, "VERSION") == 0) {
        cmd->type = CMD_VERSION;
        token = strtok(NULL, " \t\n");
        if (token) {
            strncpy(cmd->filename, token, sizeof(cmd->filename) - 1);
        } else {
            printf("Error: VERSION requires filename. Usage: VERSION <filename>\n");
            cmd->type = CMD_UNKNOWN;
            return -1;
        }
    }
    else if (strcasecmp(token, "RESTORE") == 0) {
        cmd->type = CMD_RESTORE;
        token = strtok(NULL, " \t\n");
        if (!token) {
            printf("Error: RESTORE requires filename. Usage: RESTORE <filename> <version_number>\n");
            cmd->type = CMD_UNKNOWN;
            return -1;
        }
        strncpy(cmd->filename, token, sizeof(cmd->filename) - 1);
        
        token = strtok(NULL, " \t\n");
        if (!token) {
            printf("Error: RESTORE requires version number. Usage: RESTORE <filename> <version_number>\n");
            cmd->type = CMD_UNKNOWN;
            return -1;
        }
        cmd->version_number = atoi(token);
    }
    else if (strcasecmp(token, "EXIT") == 0 || strcasecmp(token, "QUIT") == 0) {
        cmd->type = CMD_EXIT;
    }
    else if (strcasecmp(token, "HELP") == 0) {
        cmd->type = CMD_HELP;
    }
    else {
        cmd->type = CMD_UNKNOWN;
        return -1;
    }
    
    return 0;
}

void display_help() {
    printf("\n=== Network File System Commands ===\n\n");
    printf("--- Basic Operations ---\n");
    printf("VIEW                         - List files you have access to\n");
    printf("VIEW -a                      - List all files on the system\n");
    printf("VIEW -l                      - List files with details\n");
    printf("VIEW -al                     - List all files with details\n");
    printf("READ <filename>              - Display file content\n");
    printf("CREATE <filename>            - Create a new file\n");
    printf("WRITE <filename> <sent#>     - Write to a file (interactive)\n");
    printf("DELETE <filename>            - Delete a file (owner only)\n");
    printf("INFO <filename>              - Display file information\n");
    printf("STREAM <filename>            - Stream file word-by-word\n");
    printf("LIST                         - List all users\n");
    printf("ADDACCESS -R <file> <usr>    - Add read access\n");
    printf("ADDACCESS -W <file> <usr>    - Add write access\n");
    printf("REMACCESS <file> <usr>       - Remove access\n");
    printf("EXEC <filename>              - Execute file as shell commands\n");
    printf("UNDO <filename>              - Undo last change\n");
    printf("\n--- Folder Operations (BONUS) ---\n");
    printf("CREATEFOLDER <path>          - Create a folder\n");
    printf("MOVE <source> <dest>         - Move file to folder\n");
    printf("VIEWFOLDER [path]            - View folder contents (default: /)\n");
    printf("\n--- Checkpoints (BONUS) ---\n");
    printf("CHECKPOINT <file> <name>     - Create checkpoint\n");
    printf("VIEWCHECKPOINT <file> <name> - View checkpoint content\n");
    printf("REVERT <file> <name>         - Revert to checkpoint\n");
    printf("LISTCHECKPOINTS <file>       - List all checkpoints\n");
    printf("\n--- Access Requests (BONUS) ---\n");
    printf("REQUESTACCESS -R/-W <file>   - Request access to file\n");
    printf("VIEWREQUESTS                 - View pending requests (owner)\n");
    printf("APPROVE <request_id>         - Approve access request\n");
    printf("DENY <request_id>            - Deny access request\n");
    printf("\n--- Versioning (BONUS) ---\n");
    printf("VERSION <filename>           - List all versions\n");
    printf("RESTORE <file> <version#>    - Restore specific version\n");
    printf("\n--- General ---\n");
    printf("HELP                         - Display this help message\n");
    printf("EXIT                         - Quit the client\n");
    printf("\n");
}
