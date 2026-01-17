#ifndef NM_INTERFACE_H
#define NM_INTERFACE_H

#include "command_parser.h"
#include "../common/protocol.h"

// Register with Name Server
int nm_register(int nm_socket, const char* username);

// Execute command through Name Server
int nm_execute_command(int nm_socket, ParsedCommand* cmd, const char* username,
                       SSInfoMsg* ss_info);

#endif // NM_INTERFACE_H
