#include "cache.h"
#include "../common/logging.h"
#include "../common/utils.h"
#include <stdlib.h>
#include <string.h>
#include <pthread.h>

static pthread_mutex_t cache_mutex = PTHREAD_MUTEX_INITIALIZER;

LRUCache* cache_init(int capacity) {
    LRUCache* cache = (LRUCache*)malloc(sizeof(LRUCache));
    cache->capacity = capacity;
    cache->size = 0;
    cache->head = NULL;
    cache->tail = NULL;
    log_message(LOG_LEVEL_INFO, "LRU Cache initialized with capacity %d", capacity);
    return cache;
}

static void remove_node(LRUCache* cache, CacheNode* node) {
    if (node->prev) {
        node->prev->next = node->next;
    } else {
        cache->head = node->next;
    }
    
    if (node->next) {
        node->next->prev = node->prev;
    } else {
        cache->tail = node->prev;
    }
}

static void add_to_front(LRUCache* cache, CacheNode* node) {
    node->next = cache->head;
    node->prev = NULL;
    
    if (cache->head) {
        cache->head->prev = node;
    }
    cache->head = node;
    
    if (!cache->tail) {
        cache->tail = node;
    }
}

FileMetadata* cache_get(LRUCache* cache, const char* key) {
    if (!cache || !key) return NULL;
    
    pthread_mutex_lock(&cache_mutex);
    
    // Linear search (in production, use hash map)
    CacheNode* current = cache->head;
    while (current) {
        if (strcmp(current->key, key) == 0) {
            // Move to front (most recently used)
            remove_node(cache, current);
            add_to_front(cache, current);
            current->timestamp = get_current_time_ms();
            
            FileMetadata* result = current->value;
            pthread_mutex_unlock(&cache_mutex);
            log_message(LOG_LEVEL_DEBUG, "Cache hit for %s", key);
            return result;
        }
        current = current->next;
    }
    
    pthread_mutex_unlock(&cache_mutex);
    log_message(LOG_LEVEL_DEBUG, "Cache miss for %s", key);
    return NULL;
}

void cache_put(LRUCache* cache, const char* key, FileMetadata* value) {
    if (!cache || !key || !value) return;
    
    pthread_mutex_lock(&cache_mutex);
    
    // Check if already exists
    CacheNode* current = cache->head;
    while (current) {
        if (strcmp(current->key, key) == 0) {
            current->value = value;
            current->timestamp = get_current_time_ms();
            remove_node(cache, current);
            add_to_front(cache, current);
            pthread_mutex_unlock(&cache_mutex);
            return;
        }
        current = current->next;
    }
    
    // Create new node
    CacheNode* node = (CacheNode*)malloc(sizeof(CacheNode));
    strncpy(node->key, key, MAX_FILENAME_LEN - 1);
    node->value = value;
    node->timestamp = get_current_time_ms();
    
    add_to_front(cache, node);
    cache->size++;
    
    // Evict if necessary
    if (cache->size > cache->capacity) {
        CacheNode* to_remove = cache->tail;
        remove_node(cache, to_remove);
        log_message(LOG_LEVEL_DEBUG, "Evicted %s from cache", to_remove->key);
        free(to_remove);
        cache->size--;
    }
    
    pthread_mutex_unlock(&cache_mutex);
    log_message(LOG_LEVEL_DEBUG, "Added %s to cache", key);
}

void cache_invalidate(LRUCache* cache, const char* key) {
    if (!cache || !key) return;
    
    pthread_mutex_lock(&cache_mutex);
    
    CacheNode* current = cache->head;
    while (current) {
        if (strcmp(current->key, key) == 0) {
            remove_node(cache, current);
            free(current);
            cache->size--;
            log_message(LOG_LEVEL_DEBUG, "Invalidated %s from cache", key);
            break;
        }
        current = current->next;
    }
    
    pthread_mutex_unlock(&cache_mutex);
}

void cache_cleanup(LRUCache* cache) {
    if (!cache) return;
    
    CacheNode* current = cache->head;
    while (current) {
        CacheNode* next = current->next;
        free(current);
        current = next;
    }
    free(cache);
    pthread_mutex_destroy(&cache_mutex);
    log_message(LOG_LEVEL_INFO, "Cache cleaned up");
}
