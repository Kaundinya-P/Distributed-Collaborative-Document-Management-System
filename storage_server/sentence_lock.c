#include "sentence_lock.h"
#include "../common/logging.h"
#include <stdlib.h>
#include <string.h>

static SentenceLock* lock_list = NULL;
static pthread_mutex_t list_mutex = PTHREAD_MUTEX_INITIALIZER;

int sentence_lock_init() {
    log_message(LOG_LEVEL_INFO, "Sentence lock manager initialized");
    return 0;
}

static SentenceLock* find_or_create_lock(const char* filename, int sentence_index) {
    SentenceLock* current = lock_list;
    
    while (current) {
        if (strcmp(current->filename, filename) == 0 && 
            current->sentence_index == sentence_index) {
            return current;
        }
        current = current->next;
    }
    
    // Create new lock
    SentenceLock* new_lock = (SentenceLock*)malloc(sizeof(SentenceLock));
    strncpy(new_lock->filename, filename, sizeof(new_lock->filename) - 1);
    new_lock->sentence_index = sentence_index;
    new_lock->is_locked = false;
    new_lock->locked_by[0] = '\0';
    pthread_mutex_init(&new_lock->mutex, NULL);
    new_lock->next = lock_list;
    lock_list = new_lock;
    
    return new_lock;
}

int lock_sentence(const char* filename, int sentence_index, const char* username) {
    pthread_mutex_lock(&list_mutex);
    
    SentenceLock* lock = find_or_create_lock(filename, sentence_index);
    
    if (lock->is_locked) {
        pthread_mutex_unlock(&list_mutex);
        log_message(LOG_LEVEL_WARNING, "Sentence %d in %s already locked by %s",
                   sentence_index, filename, lock->locked_by);
        return -1;
    }
    
    lock->is_locked = true;
    strncpy(lock->locked_by, username, sizeof(lock->locked_by) - 1);
    
    pthread_mutex_unlock(&list_mutex);
    
    log_message(LOG_LEVEL_INFO, "Locked sentence %d in %s for %s",
               sentence_index, filename, username);
    return 0;
}

int unlock_sentence(const char* filename, int sentence_index, const char* username) {
    pthread_mutex_lock(&list_mutex);
    
    SentenceLock* current = lock_list;
    while (current) {
        if (strcmp(current->filename, filename) == 0 && 
            current->sentence_index == sentence_index) {
            
            if (!current->is_locked) {
                pthread_mutex_unlock(&list_mutex);
                return -1;
            }
            
            if (strcmp(current->locked_by, username) != 0) {
                pthread_mutex_unlock(&list_mutex);
                log_message(LOG_LEVEL_WARNING, 
                           "User %s tried to unlock sentence locked by %s",
                           username, current->locked_by);
                return -1;
            }
            
            current->is_locked = false;
            current->locked_by[0] = '\0';
            
            pthread_mutex_unlock(&list_mutex);
            
            log_message(LOG_LEVEL_INFO, "Unlocked sentence %d in %s",
                       sentence_index, filename);
            return 0;
        }
        current = current->next;
    }
    
    pthread_mutex_unlock(&list_mutex);
    return -1;
}

bool is_sentence_locked(const char* filename, int sentence_index) {
    pthread_mutex_lock(&list_mutex);
    
    SentenceLock* current = lock_list;
    while (current) {
        if (strcmp(current->filename, filename) == 0 && 
            current->sentence_index == sentence_index) {
            bool locked = current->is_locked;
            pthread_mutex_unlock(&list_mutex);
            return locked;
        }
        current = current->next;
    }
    
    pthread_mutex_unlock(&list_mutex);
    return false;
}

void sentence_lock_cleanup() {
    pthread_mutex_lock(&list_mutex);
    
    SentenceLock* current = lock_list;
    while (current) {
        SentenceLock* next = current->next;
        pthread_mutex_destroy(&current->mutex);
        free(current);
        current = next;
    }
    lock_list = NULL;
    
    pthread_mutex_unlock(&list_mutex);
    pthread_mutex_destroy(&list_mutex);
    
    log_message(LOG_LEVEL_INFO, "Sentence lock manager cleaned up");
}
