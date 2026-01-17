#ifndef CACHE_H
#define CACHE_H

#include "file_manager.h"

// LRU Cache for file lookups
typedef struct CacheNode {
    char key[MAX_FILENAME_LEN];
    FileMetadata* value;
    struct CacheNode* prev;
    struct CacheNode* next;
    long long timestamp;
} CacheNode;

typedef struct {
    CacheNode* head;
    CacheNode* tail;
    int capacity;
    int size;
} LRUCache;

// Initialize cache
LRUCache* cache_init(int capacity);

// Get from cache
FileMetadata* cache_get(LRUCache* cache, const char* key);

// Put into cache
void cache_put(LRUCache* cache, const char* key, FileMetadata* value);

// Invalidate cache entry
void cache_invalidate(LRUCache* cache, const char* key);

// Cleanup cache
void cache_cleanup(LRUCache* cache);

#endif // CACHE_H
