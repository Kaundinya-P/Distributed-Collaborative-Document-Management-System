#include "protocol.h"
#include "network.h"
#include "logging.h"
#include <string.h>

int send_message(int sockfd, MessageType type, const void* data, uint32_t length) {
    MessageHeader header;
    header.type = type;
    header.length = length;
    header.error_code = 0;
    
    if (send_data(sockfd, &header, sizeof(header)) < 0) {
        return -1;
    }
    
    if (length > 0 && data != NULL) {
        if (send_data(sockfd, data, length) < 0) {
            return -1;
        }
    }
    
    return 0;
}

int receive_message(int sockfd, MessageHeader* header, void* data, uint32_t max_length) {
    if (receive_data(sockfd, header, sizeof(MessageHeader)) < 0) {
        return -1;
    }
    
    if (header->length > 0) {
        if (header->length > max_length) {
            log_message(LOG_LEVEL_ERROR, "Message length %u exceeds max %u", 
                       header->length, max_length);
            return -1;
        }
        
        if (data != NULL) {
            if (receive_data(sockfd, data, header->length) < 0) {
                return -1;
            }
        }
    }
    
    return 0;
}

int send_error(int sockfd, uint32_t error_code) {
    MessageHeader header;
    header.type = MSG_RESPONSE_ERROR;
    header.length = 0;
    header.error_code = error_code;
    
    return send_data(sockfd, &header, sizeof(header));
}

int send_success(int sockfd) {
    MessageHeader header;
    header.type = MSG_RESPONSE_SUCCESS;
    header.length = 0;
    header.error_code = 0;
    
    return send_data(sockfd, &header, sizeof(header));
}
