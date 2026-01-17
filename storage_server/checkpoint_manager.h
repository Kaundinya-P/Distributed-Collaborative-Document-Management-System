#ifndef CHECKPOINT_MANAGER_H
#define CHECKPOINT_MANAGER_H

#include "../common/protocol.h"
#include <stdint.h>
#include <time.h>

// Types defined in protocol.h:
// - Checkpoint
// - CheckpointList
// - MAX_CHECKPOINT_NAME
// - MAX_CHECKPOINTS_PER_FILE

// Create a checkpoint for a file
int create_checkpoint(const char* filename, const char* checkpoint_name, const char* username);

// View checkpoint content
int view_checkpoint(const char* filename, const char* checkpoint_name, char* content, size_t max_len);

// Revert file to checkpoint
int revert_to_checkpoint(const char* filename, const char* checkpoint_name, const char* username);

// List all checkpoints for a file
int list_checkpoints(const char* filename, CheckpointList* list);

// Delete a checkpoint
int delete_checkpoint(const char* filename, const char* checkpoint_name);

// Initialize checkpoint directory
int init_checkpoint_system();

// Set data directory for checkpoints
void checkpoint_set_data_dir(const char* data_dir);

#endif // CHECKPOINT_MANAGER_H
