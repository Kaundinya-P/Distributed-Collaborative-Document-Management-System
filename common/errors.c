#include "errors.h"
#include <stdio.h>

const char* get_error_message(ErrorCode code) {
    switch(code) {
        case ERR_SUCCESS:
            return "Success";
        case ERR_FILE_NOT_FOUND:
            return "File not found";
        case ERR_UNAUTHORIZED_ACCESS:
            return "Unauthorized access";
        case ERR_FILE_ALREADY_EXISTS:
            return "File already exists";
        case ERR_INVALID_SENTENCE_INDEX:
            return "Invalid sentence index";
        case ERR_INVALID_WORD_INDEX:
            return "Invalid word index";
        case ERR_SENTENCE_LOCKED:
            return "Sentence is locked by another user";
        case ERR_STORAGE_SERVER_UNAVAILABLE:
            return "Storage server unavailable";
        case ERR_NAME_SERVER_UNAVAILABLE:
            return "Name server unavailable";
        case ERR_INVALID_COMMAND:
            return "Invalid command";
        case ERR_NETWORK_ERROR:
            return "Network error";
        case ERR_PERMISSION_DENIED:
            return "Permission denied";
        case ERR_USER_NOT_FOUND:
            return "User not found";
        case ERR_INVALID_FILENAME:
            return "Invalid filename";
        case ERR_FILE_IN_USE:
            return "File is in use";
        case ERR_INTERNAL_SERVER_ERROR:
            return "Internal server error";
        case ERR_TIMEOUT:
            return "Operation timeout";
        case ERR_INVALID_OPERATION:
            return "Invalid operation";
        case ERR_NO_WRITE_ACCESS:
            return "No write access";
        case ERR_NO_READ_ACCESS:
            return "No read access";
        case ERR_NOT_OWNER:
            return "Not the owner of the file";
        default:
            return "Unknown error";
    }
}

void print_error(ErrorCode code, const char* context) {
    fprintf(stderr, "ERROR [%d]: %s", code, get_error_message(code));
    if (context) {
        fprintf(stderr, " - %s", context);
    }
    fprintf(stderr, "\n");
}
