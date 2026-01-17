#ifndef LOGGING_H
#define LOGGING_H

#include <stdio.h>
#include <time.h>
#include <stdint.h>

typedef enum {
    LOG_LEVEL_DEBUG,
    LOG_LEVEL_INFO,
    LOG_LEVEL_WARNING,
    LOG_LEVEL_ERROR
} LogLevel;

// Initialize logging for a component
int init_logging(const char* log_file, const char* component_name);

// Log a message with timestamp, IP, port, and other details
void log_message(LogLevel level, const char* format, ...);

// Log request/response for traceability
void log_request(const char* from_ip, uint16_t from_port, const char* username, 
                 const char* operation, const char* details);

void log_response(const char* to_ip, uint16_t to_port, const char* operation, 
                  const char* status, const char* details);

// Close logging
void close_logging();

#endif // LOGGING_H
