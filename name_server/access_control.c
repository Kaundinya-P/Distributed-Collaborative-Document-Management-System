#include "access_control.h"
#include "../common/logging.h"
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <stdio.h>
#include <sys/stat.h>
#include <dirent.h>

#define ACL_HASH_SIZE 256
#define ACL_PERSIST_DIR "data/name_server/acls/"

static FileACL* acl_table[ACL_HASH_SIZE];
static pthread_rwlock_t acl_lock = PTHREAD_RWLOCK_INITIALIZER;

// Simple hash function
static unsigned int hash(const char* str) {
    unsigned int hash = 5381;
    int c;
    while ((c = *str++))
        hash = ((hash << 5) + hash) + c;
    return hash % ACL_HASH_SIZE;
}

// Ensure ACL directory exists
static void ensure_acl_dir() {
    struct stat st = {0};
    
    // Create data directory
    if (stat("data", &st) == -1) {
        mkdir("data", 0700);
    }
    
    // Create name_server directory
    if (stat("data/name_server", &st) == -1) {
        mkdir("data/name_server", 0700);
    }
    
    // Create acls directory
    if (stat(ACL_PERSIST_DIR, &st) == -1) {
        mkdir(ACL_PERSIST_DIR, 0700);
    }
}

// Save ACL to disk
static int save_acl_to_disk(const FileACL* acl) {
    if (!acl) return -1;
    
    ensure_acl_dir();
    
    char filepath[512];
    snprintf(filepath, sizeof(filepath), "%s%s.acl", ACL_PERSIST_DIR, acl->filename);
    
    // Replace slashes in filename with underscores for filesystem compatibility
    for (char* p = filepath + strlen(ACL_PERSIST_DIR); *p; p++) {
        if (*p == '/') *p = '_';
    }
    
    FILE* fp = fopen(filepath, "w");
    if (!fp) {
        log_message(LOG_LEVEL_ERROR, "Failed to save ACL for %s", acl->filename);
        return -1;
    }
    
    // Write owner
    fprintf(fp, "OWNER:%s\n", acl->owner);
    
    // Write access entries
    AccessEntry* entry = acl->entries;
    while (entry) {
        fprintf(fp, "USER:%s:%d\n", entry->username, entry->access);
        entry = entry->next;
    }
    
    fclose(fp);
    log_message(LOG_LEVEL_DEBUG, "Saved ACL to disk: %s", filepath);
    return 0;
}

// Load ACL from disk
static int load_acl_from_disk(const char* filename) {
    char filepath[512];
    snprintf(filepath, sizeof(filepath), "%s%s.acl", ACL_PERSIST_DIR, filename);
    
    // Replace slashes in filename with underscores
    for (char* p = filepath + strlen(ACL_PERSIST_DIR); *p; p++) {
        if (*p == '/') *p = '_';
    }
    
    FILE* fp = fopen(filepath, "r");
    if (!fp) {
        return -1;  // File doesn't exist yet
    }
    
    char line[512];
    char owner[MAX_USERNAME_LEN] = {0};
    
    // Read owner
    if (fgets(line, sizeof(line), fp)) {
        if (strncmp(line, "OWNER:", 6) == 0) {
            sscanf(line + 6, "%63s", owner);
            create_file_acl(filename, owner);
        }
    }
    
    // Read access entries
    while (fgets(line, sizeof(line), fp)) {
        if (strncmp(line, "USER:", 5) == 0) {
            char username[MAX_USERNAME_LEN];
            int access;
            if (sscanf(line + 5, "%63[^:]:%d", username, &access) == 2) {
                add_user_access(filename, username, (AccessType)access);
            }
        }
    }
    
    fclose(fp);
    log_message(LOG_LEVEL_DEBUG, "Loaded ACL from disk: %s", filepath);
    return 0;
}

// Load all ACLs from disk on startup
static void load_all_acls() {
    ensure_acl_dir();
    
    DIR* dir = opendir(ACL_PERSIST_DIR);
    if (!dir) return;
    
    struct dirent* entry;
    while ((entry = readdir(dir)) != NULL) {
        if (entry->d_name[0] == '.') continue;
        
        size_t len = strlen(entry->d_name);
        if (len > 4 && strcmp(entry->d_name + len - 4, ".acl") == 0) {
            // Extract filename (remove .acl extension and restore slashes)
            char filename[MAX_FILENAME_LEN];
            strncpy(filename, entry->d_name, len - 4);
            filename[len - 4] = '\0';
            
            // Replace underscores back to slashes
            for (char* p = filename; *p; p++) {
                if (*p == '_') *p = '/';
            }
            
            load_acl_from_disk(filename);
        }
    }
    
    closedir(dir);
    log_message(LOG_LEVEL_INFO, "Loaded existing ACLs from disk");
}

int access_control_init() {
    memset(acl_table, 0, sizeof(acl_table));
    ensure_acl_dir();
    load_all_acls();  // Load persisted ACLs on startup
    log_message(LOG_LEVEL_INFO, "Access control initialized with persistence");
    return 0;
}

int create_file_acl(const char* filename, const char* owner) {
    if (!filename || !owner) return -1;
    
    unsigned int idx = hash(filename);
    
    pthread_rwlock_wrlock(&acl_lock);
    
    // Check if ACL already exists
    FileACL* current = acl_table[idx];
    while (current) {
        if (strcmp(current->filename, filename) == 0) {
            pthread_rwlock_unlock(&acl_lock);
            return -1;
        }
        current = (FileACL*)current->entries; // Using entries as next pointer temporarily
    }
    
    FileACL* acl = (FileACL*)malloc(sizeof(FileACL));
    strncpy(acl->filename, filename, MAX_FILENAME_LEN - 1);
    strncpy(acl->owner, owner, MAX_USERNAME_LEN - 1);
    acl->entries = NULL;
    
    // Add to hash table (using simple chaining)
    acl->entries = (AccessEntry*)acl_table[idx];
    acl_table[idx] = acl;
    
    pthread_rwlock_unlock(&acl_lock);
    
    // Persist to disk
    save_acl_to_disk(acl);
    
    log_message(LOG_LEVEL_INFO, "Created ACL for file %s owned by %s", filename, owner);
    return 0;
}

static FileACL* find_acl(const char* filename) {
    unsigned int idx = hash(filename);
    FileACL* current = acl_table[idx];
    
    while (current) {
        if (strcmp(current->filename, filename) == 0) {
            return current;
        }
        // Navigate through collision chain
        current = NULL; // Simplified for now
    }
    return NULL;
}

bool has_read_access(const char* filename, const char* username) {
    if (!filename || !username) return false;
    
    pthread_rwlock_rdlock(&acl_lock);
    
    FileACL* acl = find_acl(filename);
    if (!acl) {
        pthread_rwlock_unlock(&acl_lock);
        return false;
    }
    
    // Owner always has access
    if (strcmp(acl->owner, username) == 0) {
        pthread_rwlock_unlock(&acl_lock);
        return true;
    }
    
    // Check access entries
    AccessEntry* entry = acl->entries;
    while (entry) {
        if (strcmp(entry->username, username) == 0) {
            bool has_access = (entry->access == ACCESS_READ || 
                             entry->access == ACCESS_READ_WRITE);
            pthread_rwlock_unlock(&acl_lock);
            return has_access;
        }
        entry = entry->next;
    }
    
    pthread_rwlock_unlock(&acl_lock);
    return false;
}

bool has_write_access(const char* filename, const char* username) {
    if (!filename || !username) return false;
    
    pthread_rwlock_rdlock(&acl_lock);
    
    FileACL* acl = find_acl(filename);
    if (!acl) {
        pthread_rwlock_unlock(&acl_lock);
        return false;
    }
    
    // Owner always has access
    if (strcmp(acl->owner, username) == 0) {
        pthread_rwlock_unlock(&acl_lock);
        return true;
    }
    
    // Check access entries
    AccessEntry* entry = acl->entries;
    while (entry) {
        if (strcmp(entry->username, username) == 0) {
            bool has_access = (entry->access == ACCESS_WRITE || 
                             entry->access == ACCESS_READ_WRITE);
            pthread_rwlock_unlock(&acl_lock);
            return has_access;
        }
        entry = entry->next;
    }
    
    pthread_rwlock_unlock(&acl_lock);
    return false;
}

int add_user_access(const char* filename, const char* username, AccessType access) {
    if (!filename || !username) return -1;
    
    // If WRITE access is given, automatically include READ access
    if (access == ACCESS_WRITE) {
        access = ACCESS_READ_WRITE;
    }
    
    pthread_rwlock_wrlock(&acl_lock);
    
    FileACL* acl = find_acl(filename);
    if (!acl) {
        pthread_rwlock_unlock(&acl_lock);
        return -1;
    }
    
    // Check if entry exists
    AccessEntry* entry = acl->entries;
    while (entry) {
        if (strcmp(entry->username, username) == 0) {
            // Merge permissions (bitwise OR)
            entry->access = (AccessType)(entry->access | access);
            pthread_rwlock_unlock(&acl_lock);
            log_message(LOG_LEVEL_INFO, "Updated access for %s on %s (new access: %d)", 
                       username, filename, entry->access);
            return 0;
        }
        entry = entry->next;
    }
    
    // Create new entry
    AccessEntry* new_entry = (AccessEntry*)malloc(sizeof(AccessEntry));
    strncpy(new_entry->username, username, MAX_USERNAME_LEN - 1);
    new_entry->access = access;
    new_entry->next = acl->entries;
    acl->entries = new_entry;
    
    pthread_rwlock_unlock(&acl_lock);
    
    // Persist to disk
    save_acl_to_disk(acl);
    
    log_message(LOG_LEVEL_INFO, "Added access for %s on %s", username, filename);
    return 0;
}

int remove_user_access(const char* filename, const char* username) {
    if (!filename || !username) return -1;
    
    pthread_rwlock_wrlock(&acl_lock);
    
    FileACL* acl = find_acl(filename);
    if (!acl) {
        pthread_rwlock_unlock(&acl_lock);
        return -1;
    }
    
    AccessEntry* entry = acl->entries;
    AccessEntry* prev = NULL;
    
    while (entry) {
        if (strcmp(entry->username, username) == 0) {
            if (prev) {
                prev->next = entry->next;
            } else {
                acl->entries = entry->next;
            }
            free(entry);
            pthread_rwlock_unlock(&acl_lock);
            
            // Persist to disk
            save_acl_to_disk(acl);
            
            log_message(LOG_LEVEL_INFO, "Removed access for %s on %s", username, filename);
            return 0;
        }
        prev = entry;
        entry = entry->next;
    }
    
    pthread_rwlock_unlock(&acl_lock);
    return -1;
}

AccessEntry* get_access_list(const char* filename) {
    pthread_rwlock_rdlock(&acl_lock);
    
    FileACL* acl = find_acl(filename);
    AccessEntry* result = acl ? acl->entries : NULL;
    
    pthread_rwlock_unlock(&acl_lock);
    return result;
}

int delete_file_acl(const char* filename) {
    if (!filename) return -1;
    
    pthread_rwlock_wrlock(&acl_lock);
    
    unsigned int idx = hash(filename);
    FileACL* current = acl_table[idx];
    
    if (current && strcmp(current->filename, filename) == 0) {
        acl_table[idx] = NULL;
        
        // Free access entries
        AccessEntry* entry = current->entries;
        while (entry) {
            AccessEntry* next = entry->next;
            free(entry);
            entry = next;
        }
        free(current);
        
        pthread_rwlock_unlock(&acl_lock);
        
        // Delete from disk
        char filepath[512];
        snprintf(filepath, sizeof(filepath), "%s%s.acl", ACL_PERSIST_DIR, filename);
        for (char* p = filepath + strlen(ACL_PERSIST_DIR); *p; p++) {
            if (*p == '/') *p = '_';
        }
        unlink(filepath);
        
        log_message(LOG_LEVEL_INFO, "Deleted ACL for %s", filename);
        return 0;
    }
    
    pthread_rwlock_unlock(&acl_lock);
    return -1;
}

int rename_file_acl(const char* old_filename, const char* new_filename) {
    pthread_rwlock_wrlock(&acl_lock);
    
    // Find and remove from old bucket
    unsigned int old_hash = hash(old_filename) % ACL_HASH_SIZE;
    FileACL* acl = acl_table[old_hash];
    
    if (!acl) {
        pthread_rwlock_unlock(&acl_lock);
        return -1;
    }
    
    // Remove from old bucket (assuming it's the only one with this filename in bucket)
    acl_table[old_hash] = NULL;
    
    // Update filename
    strncpy(acl->filename, new_filename, MAX_FILENAME_LEN - 1);
    acl->filename[MAX_FILENAME_LEN - 1] = '\0';
    
    // Insert into new bucket
    unsigned int new_hash = hash(new_filename) % ACL_HASH_SIZE;
    acl_table[new_hash] = acl;
    
    pthread_rwlock_unlock(&acl_lock);
    
    // Delete old ACL file
    char old_filepath[512];
    snprintf(old_filepath, sizeof(old_filepath), "%s%s.acl", ACL_PERSIST_DIR, old_filename);
    for (char* p = old_filepath + strlen(ACL_PERSIST_DIR); *p; p++) {
        if (*p == '/') *p = '_';
    }
    unlink(old_filepath);
    
    // Save with new filename
    save_acl_to_disk(acl);
    
    log_message(LOG_LEVEL_INFO, "Renamed ACL from %s to %s", old_filename, new_filename);
    return 0;
}

void access_control_cleanup() {
    pthread_rwlock_wrlock(&acl_lock);
    
    for (int i = 0; i < ACL_HASH_SIZE; i++) {
        FileACL* acl = acl_table[i];
        if (acl) {
            AccessEntry* entry = acl->entries;
            while (entry) {
                AccessEntry* next = entry->next;
                free(entry);
                entry = next;
            }
            free(acl);
        }
    }
    
    pthread_rwlock_unlock(&acl_lock);
    pthread_rwlock_destroy(&acl_lock);
    log_message(LOG_LEVEL_INFO, "Access control cleaned up");
}
