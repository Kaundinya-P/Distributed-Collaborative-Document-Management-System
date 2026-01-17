#ifndef FILE_MANAGER_H
#define FILE_MANAGER_H

#include <stdbool.h>
#include "../common/protocol.h"

// Trie node for efficient file search
typedef struct TrieNode {
    struct TrieNode* children[256];
    bool is_end_of_word;
    void* data; // Points to FileMetadata
} TrieNode;

// File metadata
typedef struct {
    char filename[MAX_FILENAME_LEN];
    char owner[MAX_USERNAME_LEN];
    char created_time[64];
    char modified_time[64];
    char accessed_time[64];
    char accessed_by[MAX_USERNAME_LEN];
    int word_count;
    int char_count;
    long size_bytes;
    int storage_server_id;
    char storage_server_ip[16];
    uint16_t storage_server_port;
    // Replication support
    int replica_ss_ids[2];  // Up to 2 replicas for fault tolerance
    int num_replicas;
} FileMetadata;

// Initialize file manager
int file_manager_init();

// Add file to the system
int add_file(const char* filename, const char* owner, int ss_id, 
             const char* ss_ip, uint16_t ss_port);

// Remove file from the system
int remove_file(const char* filename);

// Find file metadata
FileMetadata* find_file(const char* filename);

// Update file metadata
int update_file_metadata(const char* filename, int word_count, int char_count, 
                        long size_bytes);

// Update access time
int update_file_access(const char* filename, const char* username);

// Get all files (for VIEW command)
int get_all_files(char*** filenames, int* count);
int get_files_for_user(const char* username, char*** filenames, int* count);

// Replication management
int add_file_replica(const char* filename, int replica_ss_id);
int remove_file_replica(const char* filename, int replica_ss_id);
int get_file_replicas(const char* filename, int* replica_ids, int max_replicas);

// Persistence
void save_file_metadata_to_disk();
void load_file_metadata_from_disk();

// Cleanup
void file_manager_cleanup();

#endif // FILE_MANAGER_H
