#include "undo_manager.h"
#include "file_ops.h"
#include "../common/logging.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static char g_undo_dir[512] = "";  // Will be set by undo_set_data_dir()
static char g_files_dir[512] = "";  // Will be set by undo_set_data_dir()

void undo_set_data_dir(const char* data_dir) {
    snprintf(g_undo_dir, sizeof(g_undo_dir), "%s/metadata/undo/", data_dir);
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
            mkdir(tmp, 0700);
            *p = '/';
        }
    }
    mkdir(tmp, 0700);
}

static void ensure_undo_dir() {
    struct stat st = {0};
    if (stat(g_undo_dir, &st) == -1) {
        create_dir_recursive(g_undo_dir);
    }
}

static void get_undo_path(const char* filename, char* undo_path, size_t size) {
    snprintf(undo_path, size, "%s%s.undo", g_undo_dir, filename);
}

int undo_manager_init() {
    ensure_undo_dir();
    log_message(LOG_LEVEL_INFO, "Undo manager initialized");
    return 0;
}

int save_undo_state(const char* filename) {
    char* content = NULL;
    size_t size = 0;
    
    // Read current file content (may be empty or not exist)
    if (file_read(filename, &content, &size) < 0) {
        // File might be empty or newly created - save empty state
        log_message(LOG_LEVEL_INFO, "Saving empty undo state for: %s", filename);
        content = strdup("");
        size = 0;
    }
    
    // Save to undo file
    char undo_path[512];
    get_undo_path(filename, undo_path, sizeof(undo_path));
    
    ensure_undo_dir();
    
    FILE* fp = fopen(undo_path, "w");
    if (!fp) {
        log_message(LOG_LEVEL_ERROR, "Failed to create undo file for %s", filename);
        if (content) free(content);
        return -1;
    }
    
    if (size > 0) {
        fwrite(content, 1, size, fp);
    }
    fclose(fp);
    if (content) free(content);
    
    log_message(LOG_LEVEL_INFO, "Saved undo state for %s", filename);
    return 0;
}

int perform_undo(const char* filename) {
    char undo_path[512];
    get_undo_path(filename, undo_path, sizeof(undo_path));
    
    // Check if undo file exists
    FILE* fp = fopen(undo_path, "r");
    if (!fp) {
        log_message(LOG_LEVEL_WARNING, "No undo state for %s", filename);
        return -1;
    }
    
    // Read undo content
    fseek(fp, 0, SEEK_END);
    size_t size = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    
    char* content = (char*)malloc(size + 1);
    fread(content, 1, size, fp);
    content[size] = '\0';
    fclose(fp);
    
    // Write back to original file
    char filepath[512];
    snprintf(filepath, sizeof(filepath), "%s/%s", g_files_dir, filename);
    
    fp = fopen(filepath, "w");
    if (!fp) {
        log_message(LOG_LEVEL_ERROR, "Failed to write undo content for %s", filename);
        free(content);
        return -1;
    }
    
    fwrite(content, 1, size, fp);
    fclose(fp);
    free(content);
    
    // Remove undo file after use
    unlink(undo_path);
    
    log_message(LOG_LEVEL_INFO, "Performed undo for %s", filename);
    return 0;
}

int has_undo_state(const char* filename) {
    char undo_path[512];
    get_undo_path(filename, undo_path, sizeof(undo_path));
    
    FILE* fp = fopen(undo_path, "r");
    if (fp) {
        fclose(fp);
        return 1;
    }
    return 0;
}

void undo_manager_cleanup() {
    log_message(LOG_LEVEL_INFO, "Undo manager cleaned up");
}
