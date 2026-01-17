#ifndef SENTENCE_LOCK_H
#define SENTENCE_LOCK_H

#include <pthread.h>
#include <stdbool.h>

// Sentence lock entry
typedef struct SentenceLock {
    char filename[256];
    int sentence_index;
    char locked_by[64];
    pthread_mutex_t mutex;
    bool is_locked;
    struct SentenceLock* next;
} SentenceLock;

// Initialize sentence lock manager
int sentence_lock_init();

// Try to lock a sentence
int lock_sentence(const char* filename, int sentence_index, const char* username);

// Unlock a sentence
int unlock_sentence(const char* filename, int sentence_index, const char* username);

// Check if sentence is locked
bool is_sentence_locked(const char* filename, int sentence_index);

// Cleanup
void sentence_lock_cleanup();

#endif // SENTENCE_LOCK_H
