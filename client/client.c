#include "client.h"
#include "command_parser.h"
#include "nm_interface.h"
#include "ss_interface.h"
#include "ui.h"
#include "../common/network.h"
#include "../common/logging.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int client_init(ClientConfig* config) {
    // Connect to Name Server
    config->nm_socket = connect_to_server(config->nm_ip, config->nm_port);
    if (config->nm_socket < 0) {
        fprintf(stderr, "Failed to connect to Name Server at %s:%u\n",
                config->nm_ip, config->nm_port);
        return -1;
    }
    
    // Register with Name Server
    if (nm_register(config->nm_socket, config->username) < 0) {
        fprintf(stderr, "Failed to register with Name Server\n");
        close_socket(config->nm_socket);
        return -1;
    }
    
    log_message(LOG_LEVEL_INFO, "Client initialized for user %s", config->username);
    return 0;
}

void client_run(ClientConfig* config) {
    display_welcome(config->username);
    
    char input[4096];
    ParsedCommand cmd;
    
    while (1) {
        // Only show prompt if stdin is a terminal
        if (isatty(fileno(stdin))) {
            display_prompt();
        } else {
            printf("nfs> ");
            fflush(stdout);
        }
        
        if (!fgets(input, sizeof(input), stdin)) {
            // EOF or error - exit gracefully
            break;
        }
        
        // Remove trailing newline
        input[strcspn(input, "\n")] = 0;
        
        // Skip empty input
        if (strlen(input) == 0) {
            continue;
        }
        
        // Parse command
        if (parse_command(input, &cmd) < 0) {
            print_error_msg("Invalid command. Type 'HELP' for available commands.");
            continue;
        }
        
        // Handle special commands
        if (cmd.type == CMD_EXIT) {
            printf("Goodbye!\n");
            break;
        }
        
        if (cmd.type == CMD_HELP) {
            display_help();
            continue;
        }
        
        // Execute command through Name Server
        SSInfoMsg ss_info;
        int result = nm_execute_command(config->nm_socket, &cmd, config->username, &ss_info);
        
        if (result < 0) {
            // Error already displayed by nm_execute_command
            continue;
        }
        
        // If SS info received, connect to Storage Server for data operations
        if (result == 1) {
            int ss_socket = ss_connect(ss_info.ss_ip, ss_info.client_port);
            if (ss_socket < 0) {
                print_error_msg("Failed to connect to Storage Server");
                continue;
            }
            
            // Execute operation on Storage Server
            switch (cmd.type) {
                case CMD_READ:
                    ss_read_file(ss_socket, cmd.filename);
                    break;
                    
                case CMD_STREAM:
                    ss_stream_file(ss_socket, cmd.filename);
                    break;
                    
                case CMD_WRITE:
                    ss_write_file(ss_socket, cmd.filename, cmd.sentence_index, 
                                 config->username);
                    break;
                    
                case CMD_UNDO:
                    ss_undo_file(ss_socket, cmd.filename, config->username);
                    break;
                
                // BONUS: Checkpoint commands
                case CMD_CHECKPOINT:
                    ss_create_checkpoint(ss_socket, cmd.filename, cmd.checkpoint_name, config->username);
                    break;
                    
                case CMD_VIEWCHECKPOINT:
                    ss_view_checkpoint(ss_socket, cmd.filename, cmd.checkpoint_name);
                    break;
                    
                case CMD_REVERT:
                    ss_revert_checkpoint(ss_socket, cmd.filename, cmd.checkpoint_name, config->username);
                    break;
                    
                case CMD_LISTCHECKPOINTS:
                    ss_list_checkpoints(ss_socket, cmd.filename);
                    break;
                
                // BONUS: Version commands
                case CMD_VERSION:
                    ss_list_versions(ss_socket, cmd.filename);
                    break;
                    
                case CMD_RESTORE:
                    ss_restore_version(ss_socket, cmd.filename, cmd.version_number, config->username);
                    break;
                    
                default:
                    break;
            }
            
            close_socket(ss_socket);
        }
    }
}

void client_shutdown(ClientConfig* config) {
    if (config->nm_socket >= 0) {
        close_socket(config->nm_socket);
    }
    log_message(LOG_LEVEL_INFO, "Client shutdown for user %s", config->username);
}
