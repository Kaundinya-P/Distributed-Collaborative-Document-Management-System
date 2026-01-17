#include "file_ops.h"
#include "../common/logging.h"
#include "../common/utils.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static char g_data_dir[512] = "";  // Will be set by file_ops_set_data_dir()

void file_ops_set_data_dir(const char* data_dir) {
    snprintf(g_data_dir, sizeof(g_data_dir), "%s/files/", data_dir);
}

static void ensure_data_dir() {
    struct stat st = {0};
    if (stat(g_data_dir, &st) == -1) {
        mkdir(g_data_dir, 0700);
    }
}

static void get_file_path(const char* filename, char* filepath, size_t size) {
    snprintf(filepath, size, "%s%s", g_data_dir, filename);
}

int file_exists(const char* filename) {
    char filepath[512];
    get_file_path(filename, filepath, sizeof(filepath));
    return access(filepath, F_OK) == 0;
}

int file_create(const char* filename, const char* owner) {
    ensure_data_dir();
    
    if (file_exists(filename)) {
        log_message(LOG_LEVEL_WARNING, "File %s already exists", filename);
        return -1;
    }
    
    char filepath[512];
    get_file_path(filename, filepath, sizeof(filepath));
    
    FILE* fp = fopen(filepath, "w");
    if (!fp) {
        log_message(LOG_LEVEL_ERROR, "Failed to create file %s", filename);
        return -1;
    }
    
    fclose(fp);
    log_message(LOG_LEVEL_INFO, "Created file %s owned by %s", filename, owner);
    return 0;
}

int file_read(const char* filename, char** content, size_t* size) {
    char filepath[512];
    get_file_path(filename, filepath, sizeof(filepath));
    
    FILE* fp = fopen(filepath, "r");
    if (!fp) {
        log_message(LOG_LEVEL_ERROR, "Failed to open file %s", filename);
        return -1;
    }
    
    fseek(fp, 0, SEEK_END);
    *size = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    
    *content = (char*)malloc(*size + 1);
    if (!*content) {
        fclose(fp);
        return -1;
    }
    
    fread(*content, 1, *size, fp);
    (*content)[*size] = '\0';
    
    fclose(fp);
    log_message(LOG_LEVEL_INFO, "Read file %s (%zu bytes)", filename, *size);
    return 0;
}

int file_delete(const char* filename) {
    char filepath[512];
    get_file_path(filename, filepath, sizeof(filepath));
    
    if (unlink(filepath) == 0) {
        log_message(LOG_LEVEL_INFO, "Deleted file %s", filename);
        return 0;
    }
    
    log_message(LOG_LEVEL_ERROR, "Failed to delete file %s", filename);
    return -1;
}

int get_sentence_count(const char* filename) {
    char* content = NULL;
    size_t size = 0;
    
    if (file_read(filename, &content, &size) < 0) {
        return -1;
    }
    
    if (size == 0) {
        free(content);
        return 1;  // Empty file has 1 sentence (empty sentence 0)
    }
    
    // Count delimiters - each delimiter ends a sentence
    int delimiter_count = count_sentences(content);
    
    // Check if file ends with a delimiter (after trimming trailing whitespace)
    size_t i = size - 1;
    while (i > 0 && (content[i] == ' ' || content[i] == '\n' || content[i] == '\r' || content[i] == '\t')) {
        i--;
    }
    
    bool ends_with_delimiter = is_sentence_delimiter(content[i]);
    
    // Total sentences:
    // - If ends with delimiter: delimiter_count complete sentences + 1 empty trailing = delimiter_count + 1
    // - If doesn't end with delimiter: delimiter_count complete + 1 incomplete = delimiter_count + 1
    // So it's always delimiter_count + 1 for non-empty files!
    int total_sentences = delimiter_count + 1;
    
    free(content);
    return total_sentences;
}

int get_sentence(const char* filename, int sentence_index, char** sentence) {
    char* content = NULL;
    size_t size = 0;
    
    if (file_read(filename, &content, &size) < 0) {
        return -1;
    }
    
    // Parse sentences by delimiter
    int current_sentence = 0;
    char* start = content;
    char* end = content;
    
    while (*end != '\0') {
        if (is_sentence_delimiter(*end)) {
            if (current_sentence == sentence_index) {
                // Found the sentence - include the delimiter
                size_t len = end - start + 1;
                *sentence = (char*)malloc(len + 1);
                strncpy(*sentence, start, len);
                (*sentence)[len] = '\0';
                free(content);
                return 0;
            }
            current_sentence++;
            start = end + 1;
            while (*start == ' ') start++;  // Skip spaces after delimiter
        }
        end++;
    }

    // Reached EOF without finding more delimiters
    // If current_sentence matches sentence_index, return the trailing content
    // (could be empty if file ends with delimiter, or non-empty incomplete sentence)
    if (current_sentence == sentence_index) {
        size_t len = end - start;
        *sentence = (char*)malloc(len + 1);
        if (len > 0) {
            strncpy(*sentence, start, len);
        }
        (*sentence)[len] = '\0';
        free(content);
        return 0;
    }

    free(content);
    return -1;
}

int update_sentence(const char* filename, int sentence_index, const char* new_sentence) {
    char* content = NULL;
    size_t size = 0;
    
    if (file_read(filename, &content, &size) < 0) {
        return -1;
    }
    
    // Handle empty file - sentence 0
    if (size == 0 && sentence_index == 0) {
        char filepath[512];
        get_file_path(filename, filepath, sizeof(filepath));
        FILE* fp = fopen(filepath, "w");
        if (fp) {
            fwrite(new_sentence, 1, strlen(new_sentence), fp);
            fclose(fp);
        }
        free(content);
        return 0;
    }
    
    // Find the start and end positions of the sentence to replace
    int current_sentence = 0;
    char* sentence_start = content;
    char* sentence_end = content;
    char* pos = content;
    
    while (*pos != '\0') {
        if (is_sentence_delimiter(*pos)) {
            if (current_sentence == sentence_index) {
                // Found our sentence - it ends at this delimiter
                sentence_end = pos;  // Points to the delimiter itself
                
                // Find start of next sentence (skip delimiter and spaces)
                char* next_start = pos + 1;
                while (*next_start == ' ') next_start++;
                
                // Build new file content: [prefix][new_sentence][suffix]
                size_t prefix_len = sentence_start - content;
                char* suffix = (*next_start != '\0') ? next_start : NULL;
                
                size_t new_len = prefix_len + strlen(new_sentence) + (suffix ? strlen(suffix) + 1 : 0) + 2;
                char* new_content = (char*)malloc(new_len);
                new_content[0] = '\0';
                
                // Add prefix (content before this sentence)
                if (prefix_len > 0) {
                    strncpy(new_content, content, prefix_len);
                    new_content[prefix_len] = '\0';
                }
                
                // Add the new sentence content
                strcat(new_content, new_sentence);
                
                // Add suffix (remaining sentences)
                if (suffix) {
                    strcat(new_content, " ");
                    strcat(new_content, suffix);
                }
                
                // Write back
                char filepath[512];
                get_file_path(filename, filepath, sizeof(filepath));
                FILE* fp = fopen(filepath, "w");
                if (fp) {
                    fwrite(new_content, 1, strlen(new_content), fp);
                    fclose(fp);
                }
                
                free(new_content);
                free(content);
                return 0;
            }
            
            current_sentence++;
            sentence_start = pos + 1;
            while (*sentence_start == ' ') sentence_start++;  // Skip spaces after delimiter
        }
        pos++;
    }
    
    // We've scanned all delimiters without finding our sentence
    // If sentence_index == current_sentence, we want the trailing sentence
    if (current_sentence == sentence_index) {
        // Replace the trailing sentence (from sentence_start to EOF)
        size_t prefix_len = sentence_start - content;
        
        size_t new_len = prefix_len + strlen(new_sentence) + 2;
        char* new_content = (char*)malloc(new_len);
        new_content[0] = '\0';
        
        // Add prefix (content before this sentence)
        if (prefix_len > 0) {
            strncpy(new_content, content, prefix_len);
            new_content[prefix_len] = '\0';
            
            // Add space if prefix doesn't end with one
            if (new_content[prefix_len - 1] != ' ') {
                strcat(new_content, " ");
            }
        }
        
        // Add the new sentence content
        strcat(new_content, new_sentence);
        
        // Write back
        char filepath[512];
        get_file_path(filename, filepath, sizeof(filepath));
        FILE* fp = fopen(filepath, "w");
        if (fp) {
            fwrite(new_content, 1, strlen(new_content), fp);
            fclose(fp);
        }
        
        free(new_content);
        free(content);
        return 0;
    }

    free(content);
    return -1;
}

int file_write_sentence(const char* filename, int sentence_index,
                       int word_index, const char* word) {
    char* content = NULL;
    size_t size = 0;
    
    // Read existing file content (may be empty)
    file_read(filename, &content, &size);
    
    // Count existing sentences
    int num_sentences = 0;
    if (content && size > 0) {
        num_sentences = count_sentences(content);
    }
    
    // If writing to sentence 0 of empty file OR file has no sentences (incomplete sentence)
    // We need to work with the raw content as an incomplete sentence
    if (sentence_index == 0 && num_sentences == 0) {
        // Parse existing words (if any) from the incomplete sentence
        char* words[256];
        int word_count = 0;
        
        if (content && size > 0) {
            // File has content but no sentence delimiter
            char* temp = strdup(content);
            char* token = strtok(temp, " ");
            while (token && word_count < 256) {
                words[word_count++] = strdup(token);
                token = strtok(NULL, " ");
            }
            free(temp);
        }
        
        // Validate word_index (allow appending beyond current word count)
        if (word_index < 0) {
            for (int i = 0; i < word_count; i++) {
                free(words[i]);
            }
            if (content) free(content);
            return -1;
        }
        
        // Build new sentence - insert content at word_index
        char new_sentence[4096] = {0};
        
        // Add words before word_index
        for (int i = 0; i < word_index && i < word_count; i++) {
            if (strlen(new_sentence) > 0) strcat(new_sentence, " ");
            strcat(new_sentence, words[i]);
        }
        
        // Add the new content at word_index
        if (strlen(new_sentence) > 0) strcat(new_sentence, " ");
        strcat(new_sentence, word);
        
        // Add words after word_index
        for (int i = word_index; i < word_count; i++) {
            strcat(new_sentence, " ");
            strcat(new_sentence, words[i]);
        }
        
        // Clean up
        for (int i = 0; i < word_count; i++) {
            free(words[i]);
        }
        if (content) free(content);
        
        // Write to file
        char filepath[512];
        get_file_path(filename, filepath, sizeof(filepath));
        FILE* fp = fopen(filepath, "w");
        if (!fp) return -1;
        fprintf(fp, "%s", new_sentence);
        fclose(fp);
        return 0;
    }
    
    // Get current sentence
    char* sentence = NULL;
    if (get_sentence(filename, sentence_index, &sentence) < 0) {
        if (content) free(content);
        return -1;
    }
    
    // Parse words in sentence
    char* words[256];
    int word_count = 0;
    char* token = strtok(sentence, " ");
    while (token && word_count < 256) {
        words[word_count++] = strdup(token);
        token = strtok(NULL, " ");
    }
    
    // Validate word_index (allow appending beyond current word count)
    if (word_index < 0) {
        for (int i = 0; i < word_count; i++) {
            free(words[i]);
        }
        free(sentence);
        if (content) free(content);
        return -1;
    }
    
    // Build new sentence - insert content at word_index
    char new_sentence[4096] = {0};
    
    // Add words before word_index
    for (int i = 0; i < word_index && i < word_count; i++) {
        if (strlen(new_sentence) > 0) strcat(new_sentence, " ");
        strcat(new_sentence, words[i]);
    }
    
    // Add the new content at word_index
    if (strlen(new_sentence) > 0) strcat(new_sentence, " ");
    strcat(new_sentence, word);
    
    // Add words after word_index
    for (int i = word_index; i < word_count; i++) {
        strcat(new_sentence, " ");
        strcat(new_sentence, words[i]);
    }
    
    // Clean up
    for (int i = 0; i < word_count; i++) {
        free(words[i]);
    }
    free(sentence);
    if (content) free(content);
    
    // Update sentence in file
    return update_sentence(filename, sentence_index, new_sentence);
}

int get_file_metadata(const char* filename, int* word_count, int* char_count,
                     long* size_bytes) {
    char* content = NULL;
    size_t size = 0;
    
    if (file_read(filename, &content, &size) < 0) {
        return -1;
    }
    
    *size_bytes = size;
    *char_count = size;
    *word_count = count_words(content);
    
    free(content);
    return 0;
}

int folder_create(const char* foldername) {
    ensure_data_dir();
    
    char folderpath[512];
    get_file_path(foldername, folderpath, sizeof(folderpath));
    
    // Check if folder already exists
    struct stat st = {0};
    if (stat(folderpath, &st) != -1) {
        log_message(LOG_LEVEL_WARNING, "Folder %s already exists", foldername);
        return -1;  // Already exists
    }
    
    // Create directory with subdirectories if needed
    char temp_path[512];
    strncpy(temp_path, folderpath, sizeof(temp_path) - 1);
    
    // Create parent directories if needed
    char* p = temp_path + strlen(g_data_dir);  // Skip the base data dir
    while (*p) {
        if (*p == '/') {
            *p = '\0';
            mkdir(temp_path, 0700);
            *p = '/';
        }
        p++;
    }
    
    // Create the final directory
    if (mkdir(folderpath, 0700) == 0) {
        log_message(LOG_LEVEL_INFO, "Created folder %s", foldername);
        return 0;
    }
    
    log_message(LOG_LEVEL_ERROR, "Failed to create folder %s", foldername);
    return -1;
}

int folder_exists(const char* foldername) {
    char folderpath[512];
    get_file_path(foldername, folderpath, sizeof(folderpath));
    
    struct stat st = {0};
    if (stat(folderpath, &st) == 0 && S_ISDIR(st.st_mode)) {
        return 1;  // Exists and is a directory
    }
    return 0;
}

int move_file_to_folder(const char* filename, const char* foldername) {
    char src_path[512];
    char dest_path[512];
    
    get_file_path(filename, src_path, sizeof(src_path));
    
    // Build destination path: foldername/filename
    // Extract just the filename from the source path (no directories)
    const char* base_filename = strrchr(filename, '/');
    if (base_filename) {
        base_filename++;  // Skip the '/'
    } else {
        base_filename = filename;
    }
    
    // Build destination: folder/file
    char dest_file[512];
    snprintf(dest_file, sizeof(dest_file), "%s/%s", foldername, base_filename);
    get_file_path(dest_file, dest_path, sizeof(dest_path));
    
    // Check if source file exists
    if (access(src_path, F_OK) != 0) {
        log_message(LOG_LEVEL_ERROR, "Source file %s does not exist", filename);
        return -1;
    }
    
    // Check if destination folder exists
    if (!folder_exists(foldername)) {
        log_message(LOG_LEVEL_ERROR, "Destination folder %s does not exist", foldername);
        return -1;
    }
    
    // Move (rename) the file
    if (rename(src_path, dest_path) == 0) {
        log_message(LOG_LEVEL_INFO, "Moved file %s to %s", filename, foldername);
        return 0;
    }
    
    log_message(LOG_LEVEL_ERROR, "Failed to move file %s to %s", filename, foldername);
    return -1;
}
