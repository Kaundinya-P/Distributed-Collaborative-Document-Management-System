#ifndef UNDO_MANAGER_H
#define UNDO_MANAGER_H

#include <stddef.h>

// Initialize undo manager
int undo_manager_init();

// Save current state before modification
int save_undo_state(const char* filename);

// Perform undo operation
int perform_undo(const char* filename);

// Check if undo is available
int has_undo_state(const char* filename);

// Cleanup
void undo_manager_cleanup();

// Set data directory
void undo_set_data_dir(const char* data_dir);

#endif // UNDO_MANAGER_H
