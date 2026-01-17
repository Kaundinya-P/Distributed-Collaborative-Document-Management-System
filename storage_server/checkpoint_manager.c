#include "checkpoint_manager.h"
#include "version_manager.h"
#include "../common/logging.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <dirent.h>
#include <unistd.h>
#include <errno.h>

static char g_checkpoint_base_dir[512] = "";  // Will be set by checkpoint_set_data_dir()
static char g_files_dir[512] = "";  // Will be set by checkpoint_set_data_dir()

void checkpoint_set_data_dir(const char* data_dir) {
    snprintf(g_checkpoint_base_dir, sizeof(g_checkpoint_base_dir), "%s/metadata/checkpoints", data_dir);
    snprintf(g_files_dir, sizeof(g_files_dir), "%s/files", data_dir);
}

static void create_dir_recursive(const char* path) {
    char tmp[512];
    char* p = NULL;
    size_t len;

    snprintf(tmp, sizeof(tmp), "%s", path);
    len = strlen(tmp);
    if (tmp[len - 1] == '/')
        tmp[len - 1] = 0;
    
    for (p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = 0;
            mkdir(tmp, 0755);
            *p = '/';
        }
    }
    mkdir(tmp, 0755);
}

int init_checkpoint_system() {
    struct stat st = {0};
    
    if (stat(g_checkpoint_base_dir, &st) == -1) {
        create_dir_recursive(g_checkpoint_base_dir);
        if (stat(g_checkpoint_base_dir, &st) == -1) {
            log_message(LOG_LEVEL_ERROR, "Failed to create checkpoint directory: %s", strerror(errno));
            return -1;
        }
    }
    
    log_message(LOG_LEVEL_INFO, "Checkpoint system initialized at %s", g_checkpoint_base_dir);
    return 0;
}

static char* get_checkpoint_path(const char* filename, const char* checkpoint_name, char* path_buf, size_t buf_size) {
    // Create a safe filename from the checkpoint name
    char safe_filename[512];
    char safe_checkpoint[256];
    
    // Replace path separators with underscores
    strncpy(safe_filename, filename, sizeof(safe_filename) - 1);
    for (int i = 0; safe_filename[i]; i++) {
        if (safe_filename[i] == '/') safe_filename[i] = '_';
    }
    
    strncpy(safe_checkpoint, checkpoint_name, sizeof(safe_checkpoint) - 1);
    for (int i = 0; safe_checkpoint[i]; i++) {
        if (safe_checkpoint[i] == '/' || safe_checkpoint[i] == ' ') 
            safe_checkpoint[i] = '_';
    }
    
    snprintf(path_buf, buf_size, "%s/%s.%s.ckpt", g_checkpoint_base_dir, safe_filename, safe_checkpoint);
    return path_buf;
}

int create_checkpoint(const char* filename, const char* checkpoint_name, const char* username) {
    char checkpoint_path[1024];
    char source_path[512];
    
    // Get source file path
    snprintf(source_path, sizeof(source_path), "%s/%s", g_files_dir, filename);
    
    // Check if source file exists
    if (access(source_path, F_OK) != 0) {
        log_message(LOG_LEVEL_ERROR, "Source file not found: %s", source_path);
        return -1;
    }
    
    // Get checkpoint file path
    get_checkpoint_path(filename, checkpoint_name, checkpoint_path, sizeof(checkpoint_path));
    
    // Check if checkpoint already exists
    if (access(checkpoint_path, F_OK) == 0) {
        log_message(LOG_LEVEL_WARNING, "Checkpoint already exists: %s", checkpoint_name);
        return -2;  // Already exists
    }
    
    // Copy file to checkpoint
    FILE* src = fopen(source_path, "r");
    if (!src) {
        log_message(LOG_LEVEL_ERROR, "Failed to open source file: %s", strerror(errno));
        return -1;
    }
    
    FILE* dst = fopen(checkpoint_path, "w");
    if (!dst) {
        fclose(src);
        log_message(LOG_LEVEL_ERROR, "Failed to create checkpoint file: %s", strerror(errno));
        return -1;
    }
    
    // Copy content
    char buffer[4096];
    size_t bytes;
    while ((bytes = fread(buffer, 1, sizeof(buffer), src)) > 0) {
        if (fwrite(buffer, 1, bytes, dst) != bytes) {
            fclose(src);
            fclose(dst);
            unlink(checkpoint_path);
            log_message(LOG_LEVEL_ERROR, "Failed to write checkpoint: %s", strerror(errno));
            return -1;
        }
    }
    
    fclose(src);
    fclose(dst);
    
    // Create metadata file
    char meta_path[1024];
    snprintf(meta_path, sizeof(meta_path), "%s.meta", checkpoint_path);
    FILE* meta = fopen(meta_path, "w");
    if (meta) {
        fprintf(meta, "filename=%s\n", filename);
        fprintf(meta, "checkpoint=%s\n", checkpoint_name);
        fprintf(meta, "user=%s\n", username);
        fprintf(meta, "timestamp=%ld\n", time(NULL));
        fclose(meta);
    }
    
    log_message(LOG_LEVEL_INFO, "Created checkpoint '%s' for file '%s' by user '%s'", checkpoint_name, filename, username);
    printf("[CHECKPOINT] Created checkpoint '%s' for file '%s'\n", checkpoint_name, filename);
    
    return 0;
}

int view_checkpoint(const char* filename, const char* checkpoint_name, char* content, size_t max_len) {
    char checkpoint_path[1024];
    
    get_checkpoint_path(filename, checkpoint_name, checkpoint_path, sizeof(checkpoint_path));
    
    if (access(checkpoint_path, F_OK) != 0) {
        log_message(LOG_LEVEL_ERROR, "Checkpoint not found: %s", checkpoint_name);
        return -1;
    }
    
    FILE* file = fopen(checkpoint_path, "r");
    if (!file) {
        log_message(LOG_LEVEL_ERROR, "Failed to open checkpoint: %s", strerror(errno));
        return -1;
    }
    
    size_t bytes_read = fread(content, 1, max_len - 1, file);
    content[bytes_read] = '\0';
    
    fclose(file);
    
    log_message(LOG_LEVEL_INFO, "Viewed checkpoint '%s' for file '%s'", checkpoint_name, filename);
    return 0;
}

int revert_to_checkpoint(const char* filename, const char* checkpoint_name, const char* username) {
    char checkpoint_path[1024];
    char target_path[512];
    
    get_checkpoint_path(filename, checkpoint_name, checkpoint_path, sizeof(checkpoint_path));
    
    if (access(checkpoint_path, F_OK) != 0) {
        log_message(LOG_LEVEL_ERROR, "Checkpoint not found: %s", checkpoint_name);
        return -1;
    }
    
    snprintf(target_path, sizeof(target_path), "%s/%s", g_files_dir, filename);
    
    // Copy checkpoint back to original file
    FILE* src = fopen(checkpoint_path, "r");
    if (!src) {
        log_message(LOG_LEVEL_ERROR, "Failed to open checkpoint: %s", strerror(errno));
        return -1;
    }
    
    // Get checkpoint size
    fseek(src, 0, SEEK_END);
    long checkpoint_size = ftell(src);
    fseek(src, 0, SEEK_SET);
    
    FILE* dst = fopen(target_path, "w");
    if (!dst) {
        fclose(src);
        log_message(LOG_LEVEL_ERROR, "Failed to open target file: %s", strerror(errno));
        return -1;
    }
    
    char buffer[4096];
    size_t bytes;
    size_t total_copied = 0;
    while ((bytes = fread(buffer, 1, sizeof(buffer), src)) > 0) {
        if (fwrite(buffer, 1, bytes, dst) != bytes) {
            fclose(src);
            fclose(dst);
            log_message(LOG_LEVEL_ERROR, "Failed to revert file: %s", strerror(errno));
            return -1;
        }
        total_copied += bytes;
    }
    
    fclose(src);
    fclose(dst);
    
    log_message(LOG_LEVEL_INFO, "Reverted file: checkpoint_size=%ld, bytes_copied=%zu", checkpoint_size, total_copied);
    printf("[REVERT] Copied %zu bytes from checkpoint (checkpoint size: %ld)\n", total_copied, checkpoint_size);
    
    // Save as new version after revert
    char desc[256];
    snprintf(desc, sizeof(desc), "Reverted to checkpoint '%s'", checkpoint_name);
    save_version(filename, username, desc);
    
    log_message(LOG_LEVEL_INFO, "Reverted file '%s' to checkpoint '%s' by user '%s'", filename, checkpoint_name, username);
    printf("[REVERT] Reverted file '%s' to checkpoint '%s' (target: %s)\n", filename, checkpoint_name, target_path);
    
    return 0;
}

int list_checkpoints(const char* filename, CheckpointList* list) {
    DIR* dir;
    struct dirent* entry;
    
    memset(list, 0, sizeof(CheckpointList));
    strncpy(list->filename, filename, sizeof(list->filename) - 1);
    
    // Create search prefix
    char safe_filename[512];
    strncpy(safe_filename, filename, sizeof(safe_filename) - 1);
    for (int i = 0; safe_filename[i]; i++) {
        if (safe_filename[i] == '/') safe_filename[i] = '_';
    }
    
    dir = opendir(g_checkpoint_base_dir);
    if (!dir) {
        log_message(LOG_LEVEL_ERROR, "Failed to open checkpoint directory: %s", strerror(errno));
        return -1;
    }
    
    char prefix[600];
    snprintf(prefix, sizeof(prefix), "%s.", safe_filename);
    int prefix_len = strlen(prefix);
    
    while ((entry = readdir(dir)) != NULL && list->count < MAX_CHECKPOINTS_PER_FILE) {
        // Skip . and ..
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
            continue;
        
        // Skip metadata files
        if (strstr(entry->d_name, ".meta"))
            continue;
        
        // Check if file matches our filename prefix
        if (strncmp(entry->d_name, prefix, prefix_len) == 0) {
            // Extract checkpoint name
            const char* ckpt_start = entry->d_name + prefix_len;
            const char* ckpt_end = strstr(ckpt_start, ".ckpt");
            
            if (ckpt_end) {
                int name_len = ckpt_end - ckpt_start;
                if (name_len > 0 && name_len < MAX_CHECKPOINT_NAME) {
                    strncpy(list->checkpoints[list->count].name, ckpt_start, name_len);
                    list->checkpoints[list->count].name[name_len] = '\0';
                    
                    // Get timestamp from metadata if available
                    char meta_path[1024];
                    snprintf(meta_path, sizeof(meta_path), "%s/%s.meta", g_checkpoint_base_dir, entry->d_name);
                    FILE* meta = fopen(meta_path, "r");
                    if (meta) {
                        char line[256];
                        while (fgets(line, sizeof(line), meta)) {
                            if (strncmp(line, "timestamp=", 10) == 0) {
                                list->checkpoints[list->count].timestamp = strtoull(line + 10, NULL, 10);
                                break;
                            }
                        }
                        fclose(meta);
                    }
                    
                    snprintf(list->checkpoints[list->count].filepath, 
                            sizeof(list->checkpoints[list->count].filepath),
                            "%s/%s", g_checkpoint_base_dir, entry->d_name);
                    
                    list->count++;
                }
            }
        }
    }
    
    closedir(dir);
    
    log_message(LOG_LEVEL_INFO, "Listed %d checkpoints for file '%s'", list->count, filename);
    return list->count;
}

int delete_checkpoint(const char* filename, const char* checkpoint_name) {
    char checkpoint_path[1024];
    char meta_path[1024];
    
    get_checkpoint_path(filename, checkpoint_name, checkpoint_path, sizeof(checkpoint_path));
    snprintf(meta_path, sizeof(meta_path), "%s.meta", checkpoint_path);
    
    if (access(checkpoint_path, F_OK) != 0) {
        return -1;  // Checkpoint doesn't exist
    }
    
    unlink(checkpoint_path);
    unlink(meta_path);  // Remove metadata (ignore if it doesn't exist)
    
    log_message(LOG_LEVEL_INFO, "Deleted checkpoint '%s' for file '%s'", checkpoint_name, filename);
    return 0;
}
