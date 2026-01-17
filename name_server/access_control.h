#ifndef ACCESS_CONTROL_H
#define ACCESS_CONTROL_H

#include "../common/protocol.h"
#include <stdbool.h>

// Access control entry
typedef struct AccessEntry {
    char username[MAX_USERNAME_LEN];
    AccessType access;
    struct AccessEntry* next;
} AccessEntry;

// File access control list
typedef struct {
    char filename[MAX_FILENAME_LEN];
    char owner[MAX_USERNAME_LEN];
    AccessEntry* entries;
} FileACL;

// Initialize access control
int access_control_init();

// Create ACL for a new file
int create_file_acl(const char* filename, const char* owner);

// Check if user has read access
bool has_read_access(const char* filename, const char* username);

// Check if user has write access
bool has_write_access(const char* filename, const char* username);

// Add access for a user
int add_user_access(const char* filename, const char* username, AccessType access);

// Remove access for a user
int remove_user_access(const char* filename, const char* username);

// Get access list for file
AccessEntry* get_access_list(const char* filename);

// Delete ACL for file
int delete_file_acl(const char* filename);

// Rename ACL when file is moved
int rename_file_acl(const char* old_filename, const char* new_filename);

// Cleanup
void access_control_cleanup();

#endif // ACCESS_CONTROL_H
