#include "ui.h"
#include <stdio.h>
#include <string.h>

void display_welcome(const char* username) {
    printf("\n");
    printf("╔══════════════════════════════════════════════╗\n");
    printf("║   Network File System - Client Interface    ║\n");
    printf("╚══════════════════════════════════════════════╝\n");
    printf("\n");
    printf("Welcome, %s!\n", username);
    printf("Type 'HELP' for available commands or 'EXIT' to quit.\n\n");
}

void display_prompt() {
    printf("nfs> ");
    fflush(stdout);
}

void display_file_info(FileMetadata* metadata) {
    printf("\n");
    printf("╔══════════════════════════════════════════════╗\n");
    printf("║            File Information                  ║\n");
    printf("╚══════════════════════════════════════════════╝\n");
    printf("\n");
    printf("  File:          %s\n", metadata->filename);
    printf("  Owner:         %s\n", metadata->owner);
    printf("  Created:       %s\n", metadata->created_time);
    printf("  Last Modified: %s\n", metadata->modified_time);
    printf("  Last Accessed: %s by %s\n", metadata->accessed_time, metadata->accessed_by);
    printf("  Size:          %ld bytes\n", metadata->size_bytes);
    printf("  Words:         %d\n", metadata->word_count);
    printf("  Characters:    %d\n", metadata->char_count);
    printf("\n");
}

void print_success_msg(const char* msg) {
    printf("[OK] %s\n", msg);
}

void print_error_msg(const char* msg) {
    printf("[ERROR] %s\n", msg);
}
