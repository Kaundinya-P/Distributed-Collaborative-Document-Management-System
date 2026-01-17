#include "stream_handler.h"
#include "file_ops.h"
#include "../common/protocol.h"
#include "../common/network.h"
#include "../common/logging.h"
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <ctype.h>
#include <sys/stat.h>
#include <time.h>
#include <stdbool.h>

static char g_files_dir[512] = "";  // Will be set by stream_set_data_dir()

void stream_set_data_dir(const char* data_dir) {
    snprintf(g_files_dir, sizeof(g_files_dir), "%s/files", data_dir);
}

int stream_file(int client_socket, const char* filename) {
    char filepath[512];
    snprintf(filepath, sizeof(filepath), "%s/%s", g_files_dir, filename);
    
    // Track last modification time for live updates
    struct stat file_stat;
    time_t last_mtime = 0;
    
    // Track position in streaming
    size_t words_streamed = 0;
    
    // Keep streaming until file is fully streamed and hasn't been modified
    bool streaming = true;
    int no_change_count = 0;  // Count how many times we've checked without changes
    
    while (streaming) {
        // Check file modification time
        if (stat(filepath, &file_stat) < 0) {
            log_message(LOG_LEVEL_ERROR, "Failed to stat file for streaming: %s", filename);
            send_error(client_socket, ERR_FILE_NOT_FOUND);
            return -1;
        }
        
        // Read file content
        char* content = NULL;
        size_t size = 0;
        
        if (file_read(filename, &content, &size) < 0) {
            log_message(LOG_LEVEL_ERROR, "Failed to read file for streaming: %s", filename);
            send_error(client_socket, ERR_FILE_NOT_FOUND);
            return -1;
        }
        
        // Parse into words
        char** words = NULL;
        size_t word_count = 0;
        size_t word_capacity = 100;
        words = (char**)malloc(word_capacity * sizeof(char*));
        
        char word[256];
        int word_idx = 0;
        
        for (size_t i = 0; i <= size; i++) {
            if (i == size || isspace(content[i])) {
                if (word_idx > 0) {
                    word[word_idx] = '\0';
                    
                    if (word_count >= word_capacity) {
                        word_capacity *= 2;
                        words = (char**)realloc(words, word_capacity * sizeof(char*));
                    }
                    words[word_count++] = strdup(word);
                    word_idx = 0;
                }
            } else {
                if (word_idx < 255) {
                    word[word_idx++] = content[i];
                }
            }
        }
        
        // Stream new words (from words_streamed onwards)
        bool sent_new_words = false;
        for (size_t i = words_streamed; i < word_count; i++) {
            if (send_message(client_socket, MSG_STREAM_WORD, words[i], strlen(words[i]) + 1) < 0) {
                log_message(LOG_LEVEL_ERROR, "Failed to stream word");
                free(content);
                for (size_t j = 0; j < word_count; j++) {
                    free(words[j]);
                }
                free(words);
                return -1;
            }
            
            // 0.1 second delay between words
            usleep(100000);
            sent_new_words = true;
        }
        
        // Update position
        words_streamed = word_count;
        
        // Check if file was modified
        time_t current_mtime = file_stat.st_mtime;
        if (last_mtime > 0 && current_mtime != last_mtime) {
            // File was modified - continue streaming
            no_change_count = 0;
        } else if (!sent_new_words) {
            // No new words and no modification
            no_change_count++;
        } else {
            no_change_count = 0;
        }
        
        last_mtime = current_mtime;
        
        // Keep streaming for longer - stop after 50 checks with no changes (5 seconds)
        if (no_change_count >= 50) {
            streaming = false;
        }
        
        // Clean up
        free(content);
        for (size_t i = 0; i < word_count; i++) {
            free(words[i]);
        }
        free(words);
        
        // Small delay before next check (if still streaming)
        if (streaming) {
            usleep(100000);  // 0.1 second
        }
    }
    
    // Send STOP message
    send_message(client_socket, MSG_STOP, NULL, 0);
    
    log_message(LOG_LEVEL_INFO, "Streamed file %s (%zu words)", filename, words_streamed);
    return 0;
}
