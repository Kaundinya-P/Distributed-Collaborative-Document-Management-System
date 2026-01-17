#include "utils.h"
#include "protocol.h"
#include <string.h>
#include <ctype.h>
#include <time.h>
#include <sys/time.h>

char* trim_whitespace(char* str) {
    char* end;
    while(isspace((unsigned char)*str)) str++;
    if(*str == 0) return str;
    end = str + strlen(str) - 1;
    while(end > str && isspace((unsigned char)*end)) end--;
    end[1] = '\0';
    return str;
}

bool is_valid_filename(const char* filename) {
    if (!filename || strlen(filename) == 0 || strlen(filename) >= MAX_FILENAME_LEN) {
        return false;
    }
    
    // Check for invalid characters
    const char* invalid_chars = "<>:\"|?*";
    for (size_t i = 0; i < strlen(filename); i++) {
        if (strchr(invalid_chars, filename[i]) != NULL) {
            return false;
        }
    }
    
    return true;
}

void sanitize_path(char* path) {
    // Remove any path traversal attempts
    char* pos;
    while ((pos = strstr(path, "..")) != NULL) {
        memmove(pos, pos + 2, strlen(pos + 2) + 1);
    }
}

void get_current_timestamp(char* buffer, size_t size) {
    time_t now = time(NULL);
    struct tm* t = localtime(&now);
    strftime(buffer, size, "%Y-%m-%d %H:%M:%S", t);
}

long long get_current_time_ms() {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (long long)(tv.tv_sec) * 1000 + (long long)(tv.tv_usec) / 1000;
}

int count_words(const char* text) {
    if (!text) return 0;
    
    int count = 0;
    bool in_word = false;
    
    for (size_t i = 0; text[i] != '\0'; i++) {
        if (isspace(text[i])) {
            in_word = false;
        } else {
            if (!in_word) {
                count++;
                in_word = true;
            }
        }
    }
    
    return count;
}

bool is_sentence_delimiter(char c) {
    return (c == '.' || c == '!' || c == '?');
}

int count_sentences(const char* text) {
    if (!text) return 0;
    
    int count = 0;
    for (size_t i = 0; text[i] != '\0'; i++) {
        if (is_sentence_delimiter(text[i])) {
            count++;
        }
    }
    
    return count;
}
