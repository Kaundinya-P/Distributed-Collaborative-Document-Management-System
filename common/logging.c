#include "logging.h"
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <pthread.h>

static FILE* log_file = NULL;
static char component_name[64] = {0};
static pthread_mutex_t log_mutex = PTHREAD_MUTEX_INITIALIZER;

int init_logging(const char* log_filename, const char* comp_name) {
    log_file = fopen(log_filename, "a");
    if (!log_file) {
        return -1;
    }
    strncpy(component_name, comp_name, sizeof(component_name) - 1);
    return 0;
}

void log_message(LogLevel level, const char* format, ...) {
    if (!log_file) return;
    
    pthread_mutex_lock(&log_mutex);
    
    time_t now = time(NULL);
    struct tm* t = localtime(&now);
    char timestamp[64];
    strftime(timestamp, sizeof(timestamp), "%Y-%m-%d %H:%M:%S", t);
    
    const char* level_str;
    switch(level) {
        case LOG_LEVEL_DEBUG: level_str = "DEBUG"; break;
        case LOG_LEVEL_INFO: level_str = "INFO"; break;
        case LOG_LEVEL_WARNING: level_str = "WARNING"; break;
        case LOG_LEVEL_ERROR: level_str = "ERROR"; break;
        default: level_str = "UNKNOWN"; break;
    }
    
    fprintf(log_file, "[%s] [%s] [%s] ", timestamp, component_name, level_str);
    
    va_list args;
    va_start(args, format);
    vfprintf(log_file, format, args);
    va_end(args);
    
    fprintf(log_file, "\n");
    fflush(log_file);
    
    pthread_mutex_unlock(&log_mutex);
}

void log_request(const char* from_ip, uint16_t from_port, const char* username,
                 const char* operation, const char* details) {
    log_message(LOG_LEVEL_INFO, "REQUEST from %s:%u [User: %s] Operation: %s %s",
                from_ip, from_port, username ? username : "N/A", operation,
                details ? details : "");
}

void log_response(const char* to_ip, uint16_t to_port, const char* operation,
                  const char* status, const char* details) {
    log_message(LOG_LEVEL_INFO, "RESPONSE to %s:%u Operation: %s Status: %s %s",
                to_ip, to_port, operation, status, details ? details : "");
}

void close_logging() {
    if (log_file) {
        fclose(log_file);
        log_file = NULL;
    }
}
