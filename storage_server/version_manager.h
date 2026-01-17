#ifndef VERSION_MANAGER_H
#define VERSION_MANAGER_H

#include "../common/protocol.h"
#include <stdint.h>
#include <time.h>

// Types defined in protocol.h:
// - Version
// - VersionList
// - MAX_VERSION_DESCRIPTION
// - MAX_VERSIONS_PER_FILE

// Initialize version system
int init_version_system();

// Automatically save a new version after write
int save_version(const char* filename, const char* username, const char* description);

// List all versions of a file
int list_versions(const char* filename, VersionList* list);

// Restore file to specific version
int restore_version(const char* filename, uint32_t version_number, const char* username);

// View content of specific version
int view_version(const char* filename, uint32_t version_number, char* content, size_t max_len);

// Get next version number for a file
uint32_t get_next_version_number(const char* filename);

// Set data directory for versions
void version_set_data_dir(const char* data_dir);

#endif // VERSION_MANAGER_H
