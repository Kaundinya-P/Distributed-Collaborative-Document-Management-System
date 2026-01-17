#ifndef SS_INTERFACE_H
#define SS_INTERFACE_H

#include "command_parser.h"
#include "../common/protocol.h"

// Connect to Storage Server
int ss_connect(const char* ip, uint16_t port);

// Read file from Storage Server
int ss_read_file(int ss_socket, const char* filename);

// Stream file from Storage Server
int ss_stream_file(int ss_socket, const char* filename);

// Write to file on Storage Server
int ss_write_file(int ss_socket, const char* filename, int sentence_index,
                  const char* username);

// Undo operation on Storage Server
int ss_undo_file(int ss_socket, const char* filename, const char* username);

// BONUS: Checkpoint operations
int ss_create_checkpoint(int ss_socket, const char* filename, const char* checkpoint_name, const char* username);
int ss_view_checkpoint(int ss_socket, const char* filename, const char* checkpoint_name);
int ss_revert_checkpoint(int ss_socket, const char* filename, const char* checkpoint_name, const char* username);
int ss_list_checkpoints(int ss_socket, const char* filename);

// BONUS: Version operations
int ss_list_versions(int ss_socket, const char* filename);
int ss_restore_version(int ss_socket, const char* filename, uint32_t version_number, const char* username);

#endif // SS_INTERFACE_H
