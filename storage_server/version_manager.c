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

static char g_version_base_dir[512] = "";  // Will be set by version_set_data_dir()
static char g_files_dir[512] = "";  // Will be set by version_set_data_dir()

void version_set_data_dir(const char* data_dir) {
    snprintf(g_version_base_dir, sizeof(g_version_base_dir), "%s/metadata/versions", data_dir);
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

int init_version_system() {
    struct stat st = {0};
    
    if (stat(g_version_base_dir, &st) == -1) {
        create_dir_recursive(g_version_base_dir);
        if (stat(g_version_base_dir, &st) == -1) {
            log_message(LOG_LEVEL_ERROR, "Failed to create version directory: %s", strerror(errno));
            return -1;
        }
    }
    
    log_message(LOG_LEVEL_INFO, "Version system initialized at %s", g_version_base_dir);
    return 0;
}

static char* get_version_path(const char* filename, uint32_t version_number, char* path_buf, size_t buf_size) {
    char safe_filename[512];
    
    // Replace path separators with underscores
    strncpy(safe_filename, filename, sizeof(safe_filename) - 1);
    for (int i = 0; safe_filename[i]; i++) {
        if (safe_filename[i] == '/') safe_filename[i] = '_';
    }
    
    snprintf(path_buf, buf_size, "%s/%s.v%u", g_version_base_dir, safe_filename, version_number);
    return path_buf;
}

uint32_t get_next_version_number(const char* filename) {
    DIR* dir;
    struct dirent* entry;
    uint32_t max_version = 0;
    
    char safe_filename[512];
    strncpy(safe_filename, filename, sizeof(safe_filename) - 1);
    for (int i = 0; safe_filename[i]; i++) {
        if (safe_filename[i] == '/') safe_filename[i] = '_';
    }
    
    dir = opendir(g_version_base_dir);
    if (!dir) {
        return 1;  // First version
    }
    
    char prefix[600];
    snprintf(prefix, sizeof(prefix), "%s.v", safe_filename);
    int prefix_len = strlen(prefix);
    
    while ((entry = readdir(dir)) != NULL) {
        if (strncmp(entry->d_name, prefix, prefix_len) == 0) {
            uint32_t ver = atoi(entry->d_name + prefix_len);
            if (ver > max_version) {
                max_version = ver;
            }
        }
    }
    
    closedir(dir);
    return max_version + 1;
}

int save_version(const char* filename, const char* username, const char* description) {
    char version_path[1024];
    char source_path[512];
    
    uint32_t version_number = get_next_version_number(filename);
    
    // Get source file path
    snprintf(source_path, sizeof(source_path), "%s/%s", g_files_dir, filename);
    
    // Check if source file exists
    if (access(source_path, F_OK) != 0) {
        log_message(LOG_LEVEL_ERROR, "Source file not found: %s", source_path);
        return -1;
    }
    
    // Get version file path
    get_version_path(filename, version_number, version_path, sizeof(version_path));
    
    // Copy file to version
    FILE* src = fopen(source_path, "r");
    if (!src) {
        log_message(LOG_LEVEL_ERROR, "Failed to open source file: %s", strerror(errno));
        return -1;
    }
    
    FILE* dst = fopen(version_path, "w");
    if (!dst) {
        fclose(src);
        log_message(LOG_LEVEL_ERROR, "Failed to create version file: %s", strerror(errno));
        return -1;
    }
    
    // Copy content
    char buffer[4096];
    size_t bytes;
    size_t total_bytes = 0;
    while ((bytes = fread(buffer, 1, sizeof(buffer), src)) > 0) {
        if (fwrite(buffer, 1, bytes, dst) != bytes) {
            fclose(src);
            fclose(dst);
            unlink(version_path);
            log_message(LOG_LEVEL_ERROR, "Failed to write version: %s", strerror(errno));
            return -1;
        }
        total_bytes += bytes;
    }
    
    fclose(src);
    fclose(dst);
    
    // Create metadata file
    char meta_path[1024];
    snprintf(meta_path, sizeof(meta_path), "%s.meta", version_path);
    FILE* meta = fopen(meta_path, "w");
    if (meta) {
        fprintf(meta, "filename=%s\n", filename);
        fprintf(meta, "version=%u\n", version_number);
        fprintf(meta, "user=%s\n", username);
        fprintf(meta, "timestamp=%ld\n", time(NULL));
        fprintf(meta, "size=%zu\n", total_bytes);
        fprintf(meta, "description=%s\n", description);
        fclose(meta);
    }
    
    log_message(LOG_LEVEL_INFO, "Created version %u for file '%s' by user '%s'", version_number, filename, username);
    printf("[VERSION] Saved version %u for file '%s' (size: %zu bytes)\n", version_number, filename, total_bytes);
    
    return version_number;
}

int list_versions(const char* filename, VersionList* list) {
    DIR* dir;
    struct dirent* entry;
    
    memset(list, 0, sizeof(VersionList));
    strncpy(list->filename, filename, sizeof(list->filename) - 1);
    
    char safe_filename[512];
    strncpy(safe_filename, filename, sizeof(safe_filename) - 1);
    for (int i = 0; safe_filename[i]; i++) {
        if (safe_filename[i] == '/') safe_filename[i] = '_';
    }
    
    dir = opendir(g_version_base_dir);
    if (!dir) {
        log_message(LOG_LEVEL_ERROR, "Failed to open version directory: %s", strerror(errno));
        return -1;
    }
    
    char prefix[600];
    snprintf(prefix, sizeof(prefix), "%s.v", safe_filename);
    int prefix_len = strlen(prefix);
    
    while ((entry = readdir(dir)) != NULL && list->count < MAX_VERSIONS_PER_FILE) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
            continue;
        
        if (strstr(entry->d_name, ".meta"))
            continue;
        
        if (strncmp(entry->d_name, prefix, prefix_len) == 0) {
            uint32_t ver = atoi(entry->d_name + prefix_len);
            
            list->versions[list->count].version_number = ver;
            
            // Get metadata
            char meta_path[1024];
            snprintf(meta_path, sizeof(meta_path), "%s/%s.meta", g_version_base_dir, entry->d_name);
            FILE* meta = fopen(meta_path, "r");
            if (meta) {
                char line[512];
                while (fgets(line, sizeof(line), meta)) {
                    if (strncmp(line, "timestamp=", 10) == 0) {
                        list->versions[list->count].timestamp = strtoull(line + 10, NULL, 10);
                    } else if (strncmp(line, "user=", 5) == 0) {
                        sscanf(line + 5, "%63s", list->versions[list->count].username);
                    } else if (strncmp(line, "size=", 5) == 0) {
                        list->versions[list->count].file_size = strtoull(line + 5, NULL, 10);
                    } else if (strncmp(line, "description=", 12) == 0) {
                        // Remove newline
                        int len = strlen(line + 12);
                        if (len > 0 && line[12 + len - 1] == '\n') {
                            line[12 + len - 1] = '\0';
                        }
                        strncpy(list->versions[list->count].description, line + 12, 
                               sizeof(list->versions[list->count].description) - 1);
                    }
                }
                fclose(meta);
            }
            
            snprintf(list->versions[list->count].filepath,
                    sizeof(list->versions[list->count].filepath),
                    "%s/%s", g_version_base_dir, entry->d_name);
            
            list->count++;
        }
    }
    
    closedir(dir);
    
    // Sort versions by version number (descending - newest first)
    for (int i = 0; i < list->count - 1; i++) {
        for (int j = i + 1; j < list->count; j++) {
            if (list->versions[i].version_number < list->versions[j].version_number) {
                Version temp = list->versions[i];
                list->versions[i] = list->versions[j];
                list->versions[j] = temp;
            }
        }
    }
    
    log_message(LOG_LEVEL_INFO, "Listed %d versions for file '%s'", list->count, filename);
    return list->count;
}

int view_version(const char* filename, uint32_t version_number, char* content, size_t max_len) {
    char version_path[1024];
    
    get_version_path(filename, version_number, version_path, sizeof(version_path));
    
    if (access(version_path, F_OK) != 0) {
        log_message(LOG_LEVEL_ERROR, "Version %u not found for file '%s'", version_number, filename);
        return -1;
    }
    
    FILE* file = fopen(version_path, "r");
    if (!file) {
        log_message(LOG_LEVEL_ERROR, "Failed to open version: %s", strerror(errno));
        return -1;
    }
    
    size_t bytes_read = fread(content, 1, max_len - 1, file);
    content[bytes_read] = '\0';
    
    fclose(file);
    
    log_message(LOG_LEVEL_INFO, "Viewed version %u for file '%s'", version_number, filename);
    return 0;
}

int restore_version(const char* filename, uint32_t version_number, const char* username) {
    char version_path[1024];
    char target_path[512];
    
    get_version_path(filename, version_number, version_path, sizeof(version_path));
    
    if (access(version_path, F_OK) != 0) {
        log_message(LOG_LEVEL_ERROR, "Version %u not found for file '%s'", version_number, filename);
        return -1;
    }
    
    snprintf(target_path, sizeof(target_path), "%s/%s", g_files_dir, filename);
    
    // Copy version back to original file
    FILE* src = fopen(version_path, "r");
    if (!src) {
        log_message(LOG_LEVEL_ERROR, "Failed to open version: %s", strerror(errno));
        return -1;
    }
    
    FILE* dst = fopen(target_path, "w");
    if (!dst) {
        fclose(src);
        log_message(LOG_LEVEL_ERROR, "Failed to open target file: %s", strerror(errno));
        return -1;
    }
    
    char buffer[4096];
    size_t bytes;
    while ((bytes = fread(buffer, 1, sizeof(buffer), src)) > 0) {
        if (fwrite(buffer, 1, bytes, dst) != bytes) {
            fclose(src);
            fclose(dst);
            log_message(LOG_LEVEL_ERROR, "Failed to restore version: %s", strerror(errno));
            return -1;
        }
    }
    
    fclose(src);
    fclose(dst);
    
    // Save this restoration as a new version
    char desc[256];
    snprintf(desc, sizeof(desc), "Restored from version %u by %s", version_number, username);
    save_version(filename, username, desc);
    
    log_message(LOG_LEVEL_INFO, "Restored file '%s' to version %u by user '%s'", filename, version_number, username);
    printf("[RESTORE] Restored file '%s' to version %u\n", filename, version_number);
    
    return 0;
}
