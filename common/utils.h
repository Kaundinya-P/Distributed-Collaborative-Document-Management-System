#ifndef UTILS_H
#define UTILS_H

#include <stddef.h>
#include <stdbool.h>

// String utilities
char* trim_whitespace(char* str);
bool is_valid_filename(const char* filename);
void sanitize_path(char* path);

// Time utilities
void get_current_timestamp(char* buffer, size_t size);
long long get_current_time_ms();

// File utilities
int count_words(const char* text);
int count_sentences(const char* text);
bool is_sentence_delimiter(char c);

#endif // UTILS_H
