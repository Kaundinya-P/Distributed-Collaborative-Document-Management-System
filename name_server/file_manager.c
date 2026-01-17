#include "file_manager.h"
#include "../common/logging.h"
#include "../common/utils.h"
#include <stdlib.h>
#include <string.h>
#include <pthread.h>

static TrieNode* root = NULL;
static pthread_rwlock_t trie_lock = PTHREAD_RWLOCK_INITIALIZER;

// Create a new trie node
static TrieNode* create_trie_node() {
    TrieNode* node = (TrieNode*)calloc(1, sizeof(TrieNode));
    return node;
}

int file_manager_init() {
    root = create_trie_node();
    if (!root) {
        log_message(LOG_LEVEL_ERROR, "Failed to initialize file manager");
        return -1;
    }
    log_message(LOG_LEVEL_INFO, "File manager initialized");
    return 0;
}

int add_file(const char* filename, const char* owner, int ss_id,
             const char* ss_ip, uint16_t ss_port) {
    if (!filename || !owner) return -1;
    
    pthread_rwlock_wrlock(&trie_lock);
    
    // Navigate/create trie path
    TrieNode* current = root;
    for (size_t i = 0; filename[i] != '\0'; i++) {
        unsigned char c = (unsigned char)filename[i];
        if (!current->children[c]) {
            current->children[c] = create_trie_node();
        }
        current = current->children[c];
    }
    
    // Check if file already exists
    if (current->is_end_of_word && current->data) {
        pthread_rwlock_unlock(&trie_lock);
        log_message(LOG_LEVEL_WARNING, "File %s already exists", filename);
        return -1;
    }
    
    // Create metadata
    FileMetadata* metadata = (FileMetadata*)malloc(sizeof(FileMetadata));
    strncpy(metadata->filename, filename, MAX_FILENAME_LEN - 1);
    strncpy(metadata->owner, owner, MAX_USERNAME_LEN - 1);
    metadata->storage_server_id = ss_id;
    strncpy(metadata->storage_server_ip, ss_ip, 15);
    metadata->storage_server_port = ss_port;
    
    get_current_timestamp(metadata->created_time, sizeof(metadata->created_time));
    strncpy(metadata->modified_time, metadata->created_time, sizeof(metadata->modified_time));
    strncpy(metadata->accessed_time, metadata->created_time, sizeof(metadata->accessed_time));
    strncpy(metadata->accessed_by, owner, MAX_USERNAME_LEN - 1);
    
    metadata->word_count = 0;
    metadata->char_count = 0;
    metadata->size_bytes = 0;
    
    // Initialize replication
    metadata->num_replicas = 0;
    for (int i = 0; i < 2; i++) {
        metadata->replica_ss_ids[i] = -1;
    }
    
    current->is_end_of_word = true;
    current->data = metadata;
    
    pthread_rwlock_unlock(&trie_lock);
    
    log_message(LOG_LEVEL_INFO, "Added file %s owned by %s on SS %d", 
                filename, owner, ss_id);
    
    // Persist to disk
    save_file_metadata_to_disk();
    
    return 0;
}

int remove_file(const char* filename) {
    if (!filename) return -1;
    
    pthread_rwlock_wrlock(&trie_lock);
    
    TrieNode* current = root;
    for (size_t i = 0; filename[i] != '\0'; i++) {
        unsigned char c = (unsigned char)filename[i];
        if (!current->children[c]) {
            pthread_rwlock_unlock(&trie_lock);
            return -1;
        }
        current = current->children[c];
    }
    
    if (current->is_end_of_word && current->data) {
        free(current->data);
        current->data = NULL;
        current->is_end_of_word = false;
        pthread_rwlock_unlock(&trie_lock);
        log_message(LOG_LEVEL_INFO, "Removed file %s", filename);
        
        // Persist to disk
        save_file_metadata_to_disk();
        
        return 0;
    }
    
    pthread_rwlock_unlock(&trie_lock);
    return -1;
}

FileMetadata* find_file(const char* filename) {
    if (!filename) return NULL;
    
    pthread_rwlock_rdlock(&trie_lock);
    
    TrieNode* current = root;
    for (size_t i = 0; filename[i] != '\0'; i++) {
        unsigned char c = (unsigned char)filename[i];
        if (!current->children[c]) {
            pthread_rwlock_unlock(&trie_lock);
            return NULL;
        }
        current = current->children[c];
    }
    
    FileMetadata* result = NULL;
    if (current->is_end_of_word && current->data) {
        result = (FileMetadata*)current->data;
    }
    
    pthread_rwlock_unlock(&trie_lock);
    return result;
}

int update_file_metadata(const char* filename, int word_count, int char_count,
                        long size_bytes) {
    FileMetadata* metadata = find_file(filename);
    if (!metadata) return -1;
    
    pthread_rwlock_wrlock(&trie_lock);
    metadata->word_count = word_count;
    metadata->char_count = char_count;
    metadata->size_bytes = size_bytes;
    get_current_timestamp(metadata->modified_time, sizeof(metadata->modified_time));
    pthread_rwlock_unlock(&trie_lock);
    
    return 0;
}

int update_file_access(const char* filename, const char* username) {
    FileMetadata* metadata = find_file(filename);
    if (!metadata) return -1;
    
    pthread_rwlock_wrlock(&trie_lock);
    get_current_timestamp(metadata->accessed_time, sizeof(metadata->accessed_time));
    strncpy(metadata->accessed_by, username, MAX_USERNAME_LEN - 1);
    pthread_rwlock_unlock(&trie_lock);
    
    return 0;
}

// Helper function to collect all files from trie
static void collect_files_recursive(TrieNode* node, char*** filenames, int* count, int* capacity) {
    if (!node) return;
    
    if (node->is_end_of_word && node->data) {
        if (*count >= *capacity) {
            *capacity *= 2;
            *filenames = (char**)realloc(*filenames, (*capacity) * sizeof(char*));
        }
        FileMetadata* metadata = (FileMetadata*)node->data;
        (*filenames)[*count] = strdup(metadata->filename);
        (*count)++;
    }
    
    for (int i = 0; i < 256; i++) {
        if (node->children[i]) {
            collect_files_recursive(node->children[i], filenames, count, capacity);
        }
    }
}

int get_all_files(char*** filenames, int* count) {
    *count = 0;
    int capacity = 10;
    *filenames = (char**)malloc(capacity * sizeof(char*));
    
    pthread_rwlock_rdlock(&trie_lock);
    collect_files_recursive(root, filenames, count, &capacity);
    pthread_rwlock_unlock(&trie_lock);
    
    return 0;
}

int get_files_for_user(const char* username, char*** filenames, int* count) {
    (void)username;  // Mark as intentionally unused for now
    
    // Get all files first, then filter by access
    char** all_files = NULL;
    int all_count = 0;
    get_all_files(&all_files, &all_count);
    
    // Allocate array for accessible files
    char** accessible = (char**)malloc(all_count * sizeof(char*));
    int accessible_count = 0;
    
    pthread_rwlock_rdlock(&trie_lock);
    
    for (int i = 0; i < all_count; i++) {
        FileMetadata* file = find_file(all_files[i]);
        if (file) {
            // User can see file if they are the owner OR have read/write access
            bool has_access = false;
            
            // Check if owner
            if (strcmp(file->owner, username) == 0) {
                has_access = true;
            } else {
                // Check access control list
                has_access = has_read_access(all_files[i], username) ||
                           has_write_access(all_files[i], username);
            }
            
            if (has_access) {
                accessible[accessible_count++] = strdup(all_files[i]);
            }
        }
        free(all_files[i]);
    }
    
    pthread_rwlock_unlock(&trie_lock);
    free(all_files);
    
    *filenames = accessible;
    *count = accessible_count;
    return 0;
}

void file_manager_cleanup() {
    // TODO: Free trie recursively
    pthread_rwlock_destroy(&trie_lock);
    log_message(LOG_LEVEL_INFO, "File manager cleaned up");
}

// Replication management functions
int add_file_replica(const char* filename, int replica_ss_id) {
    FileMetadata* metadata = find_file(filename);
    if (!metadata) return -1;
    
    pthread_rwlock_wrlock(&trie_lock);
    
    // Check if already a replica
    for (int i = 0; i < metadata->num_replicas; i++) {
        if (metadata->replica_ss_ids[i] == replica_ss_id) {
            pthread_rwlock_unlock(&trie_lock);
            return 0; // Already replicated
        }
    }
    
    // Add replica if space available
    if (metadata->num_replicas < 2) {
        metadata->replica_ss_ids[metadata->num_replicas] = replica_ss_id;
        metadata->num_replicas++;
        pthread_rwlock_unlock(&trie_lock);
        log_message(LOG_LEVEL_INFO, "Added replica SS %d for file %s", replica_ss_id, filename);
        return 0;
    }
    
    pthread_rwlock_unlock(&trie_lock);
    return -1; // No space for more replicas
}

int remove_file_replica(const char* filename, int replica_ss_id) {
    FileMetadata* metadata = find_file(filename);
    if (!metadata) return -1;
    
    pthread_rwlock_wrlock(&trie_lock);
    
    for (int i = 0; i < metadata->num_replicas; i++) {
        if (metadata->replica_ss_ids[i] == replica_ss_id) {
            // Shift remaining replicas
            for (int j = i; j < metadata->num_replicas - 1; j++) {
                metadata->replica_ss_ids[j] = metadata->replica_ss_ids[j + 1];
            }
            metadata->replica_ss_ids[metadata->num_replicas - 1] = -1;
            metadata->num_replicas--;
            pthread_rwlock_unlock(&trie_lock);
            log_message(LOG_LEVEL_INFO, "Removed replica SS %d for file %s", replica_ss_id, filename);
            return 0;
        }
    }
    
    pthread_rwlock_unlock(&trie_lock);
    return -1;
}

int get_file_replicas(const char* filename, int* replica_ids, int max_replicas) {
    FileMetadata* metadata = find_file(filename);
    if (!metadata || !replica_ids) return 0;
    
    pthread_rwlock_rdlock(&trie_lock);
    
    int count = metadata->num_replicas < max_replicas ? metadata->num_replicas : max_replicas;
    for (int i = 0; i < count; i++) {
        replica_ids[i] = metadata->replica_ss_ids[i];
    }
    
    pthread_rwlock_unlock(&trie_lock);
    return count;
}

// Persistence functions
static void collect_all_metadata_recursive(TrieNode* node, char* prefix, int depth, FileMetadata*** list, int* count, int* capacity) {
    if (!node) return;
    
    if (node->is_end_of_word && node->data) {
        if (*count >= *capacity) {
            *capacity *= 2;
            *list = realloc(*list, (*capacity) * sizeof(FileMetadata*));
        }
        (*list)[(*count)++] = (FileMetadata*)node->data;
    }
    
    for (int i = 0; i < 256; i++) {
        if (node->children[i]) {
            prefix[depth] = (char)i;
            prefix[depth + 1] = '\0';
            collect_all_metadata_recursive(node->children[i], prefix, depth + 1, list, count, capacity);
        }
    }
}

void save_file_metadata_to_disk() {
    pthread_rwlock_rdlock(&trie_lock);
    
    FILE* fp = fopen("data/name_server/file_metadata.dat", "w");
    if (!fp) {
        log_message(LOG_LEVEL_ERROR, "Failed to save file metadata");
        pthread_rwlock_unlock(&trie_lock);
        return;
    }
    
    // Collect all metadata
    FileMetadata** list = malloc(100 * sizeof(FileMetadata*));
    int count = 0;
    int capacity = 100;
    char prefix[512] = {0};
    
    collect_all_metadata_recursive(root, prefix, 0, &list, &count, &capacity);
    
    // Write count
    fprintf(fp, "%d\n", count);
    
    // Write each metadata
    for (int i = 0; i < count; i++) {
        FileMetadata* m = list[i];
        fprintf(fp, "%s|%s|%s|%s|%s|%s|%d|%d|%ld|%d|%s|%u|%d",
                m->filename, m->owner, m->created_time, m->modified_time,
                m->accessed_time, m->accessed_by, m->word_count, m->char_count,
                m->size_bytes, m->storage_server_id, m->storage_server_ip,
                m->storage_server_port, m->num_replicas);
        
        for (int j = 0; j < m->num_replicas; j++) {
            fprintf(fp, "|%d", m->replica_ss_ids[j]);
        }
        fprintf(fp, "\n");
    }
    
    fclose(fp);
    free(list);
    pthread_rwlock_unlock(&trie_lock);
    
    log_message(LOG_LEVEL_INFO, "Saved %d file metadata entries to disk", count);
}

void load_file_metadata_from_disk() {
    FILE* fp = fopen("data/name_server/file_metadata.dat", "r");
    if (!fp) {
        log_message(LOG_LEVEL_INFO, "No existing file metadata to load");
        return;
    }
    
    int count = 0;
    if (fscanf(fp, "%d\n", &count) != 1) {
        fclose(fp);
        return;
    }
    
    char line[2048];
    for (int i = 0; i < count; i++) {
        if (!fgets(line, sizeof(line), fp)) break;
        
        FileMetadata* m = malloc(sizeof(FileMetadata));
        int num_replicas = 0;
        
        char* tok = strtok(line, "|");
        if (tok) strncpy(m->filename, tok, MAX_FILENAME_LEN - 1);
        
        tok = strtok(NULL, "|");
        if (tok) strncpy(m->owner, tok, MAX_USERNAME_LEN - 1);
        
        tok = strtok(NULL, "|");
        if (tok) strncpy(m->created_time, tok, sizeof(m->created_time) - 1);
        
        tok = strtok(NULL, "|");
        if (tok) strncpy(m->modified_time, tok, sizeof(m->modified_time) - 1);
        
        tok = strtok(NULL, "|");
        if (tok) strncpy(m->accessed_time, tok, sizeof(m->accessed_time) - 1);
        
        tok = strtok(NULL, "|");
        if (tok) strncpy(m->accessed_by, tok, MAX_USERNAME_LEN - 1);
        
        tok = strtok(NULL, "|");
        if (tok) m->word_count = atoi(tok);
        
        tok = strtok(NULL, "|");
        if (tok) m->char_count = atoi(tok);
        
        tok = strtok(NULL, "|");
        if (tok) m->size_bytes = atol(tok);
        
        tok = strtok(NULL, "|");
        if (tok) m->storage_server_id = atoi(tok);
        
        tok = strtok(NULL, "|");
        if (tok) strncpy(m->storage_server_ip, tok, 15);
        
        tok = strtok(NULL, "|");
        if (tok) m->storage_server_port = (uint16_t)atoi(tok);
        
        tok = strtok(NULL, "|");
        if (tok) num_replicas = atoi(tok);
        
        m->num_replicas = num_replicas;
        for (int j = 0; j < num_replicas && j < 2; j++) {
            tok = strtok(NULL, "|\n");
            if (tok) m->replica_ss_ids[j] = atoi(tok);
        }
        
        // Insert into trie
        pthread_rwlock_wrlock(&trie_lock);
        TrieNode* current = root;
        for (size_t j = 0; m->filename[j] != '\0'; j++) {
            unsigned char c = (unsigned char)m->filename[j];
            if (!current->children[c]) {
                current->children[c] = create_trie_node();
            }
            current = current->children[c];
        }
        current->is_end_of_word = true;
        current->data = m;
        pthread_rwlock_unlock(&trie_lock);
    }
    
    fclose(fp);
    log_message(LOG_LEVEL_INFO, "Loaded %d file metadata entries from disk", count);
}

