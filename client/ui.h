#ifndef UI_H
#define UI_H

#include "../common/protocol.h"
#include "../name_server/file_manager.h"
#include "command_parser.h"

// Display welcome message
void display_welcome(const char* username);

// Display prompt
void display_prompt();

// Display file information
void display_file_info(FileMetadata* metadata);

// Print success message
void print_success_msg(const char* msg);

// Print error message
void print_error_msg(const char* msg);

#endif // UI_H
