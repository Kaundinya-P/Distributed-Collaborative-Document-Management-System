#ifndef ERRORS_H
#define ERRORS_H

// Error codes for the NFS system
typedef enum {
    ERR_SUCCESS = 0,
    ERR_FILE_NOT_FOUND = 1,
    ERR_UNAUTHORIZED_ACCESS = 2,
    ERR_FILE_ALREADY_EXISTS = 3,
    ERR_INVALID_SENTENCE_INDEX = 4,
    ERR_INVALID_WORD_INDEX = 5,
    ERR_SENTENCE_LOCKED = 6,
    ERR_STORAGE_SERVER_UNAVAILABLE = 7,
    ERR_NAME_SERVER_UNAVAILABLE = 8,
    ERR_INVALID_COMMAND = 9,
    ERR_NETWORK_ERROR = 10,
    ERR_PERMISSION_DENIED = 11,
    ERR_USER_NOT_FOUND = 12,
    ERR_INVALID_FILENAME = 13,
    ERR_FILE_IN_USE = 14,
    ERR_INTERNAL_SERVER_ERROR = 15,
    ERR_TIMEOUT = 16,
    ERR_INVALID_OPERATION = 17,
    ERR_NO_WRITE_ACCESS = 18,
    ERR_NO_READ_ACCESS = 19,
    ERR_NOT_OWNER = 20,
    ERR_UNKNOWN = 99
} ErrorCode;

// Error message strings
const char* get_error_message(ErrorCode code);

// Print error message
void print_error(ErrorCode code, const char* context);

#endif // ERRORS_H
