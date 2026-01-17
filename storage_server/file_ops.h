#ifndef FILE_OPS_H
#define FILE_OPS_H

#include <stddef.h>

// Initialize file operations with data directory
void file_ops_set_data_dir(const char* data_dir);

// File operations
int file_create(const char* filename, const char* owner);
int file_read(const char* filename, char** content, size_t* size);
int file_write_sentence(const char* filename, int sentence_index, 
                       int word_index, const char* word);
int file_delete(const char* filename);

// Sentence operations
int get_sentence_count(const char* filename);
int get_sentence(const char* filename, int sentence_index, char** sentence);
int update_sentence(const char* filename, int sentence_index, const char* new_sentence);

// Metadata operations
int get_file_metadata(const char* filename, int* word_count, int* char_count, 
                     long* size_bytes);

// File checking
int file_exists(const char* filename);

// Folder operations
int folder_create(const char* foldername);
int folder_exists(const char* foldername);
int move_file_to_folder(const char* filename, const char* foldername);

#endif // FILE_OPS_H
