#include "network.h"
#include "logging.h"
#include <unistd.h>
#include <string.h>
#include <errno.h>

int create_server_socket(int port) {
    int sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sockfd < 0) {
        log_message(LOG_LEVEL_ERROR, "Failed to create socket: %s", strerror(errno));
        return -1;
    }
    
    int opt = 1;
    if (setsockopt(sockfd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        log_message(LOG_LEVEL_WARNING, "Failed to set SO_REUSEADDR: %s", strerror(errno));
    }
    
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(port);
    
    if (bind(sockfd, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        log_message(LOG_LEVEL_ERROR, "Failed to bind to port %d: %s", port, strerror(errno));
        close(sockfd);
        return -1;
    }
    
    if (listen(sockfd, 10) < 0) {
        log_message(LOG_LEVEL_ERROR, "Failed to listen: %s", strerror(errno));
        close(sockfd);
        return -1;
    }
    
    log_message(LOG_LEVEL_INFO, "Server socket created on port %d", port);
    return sockfd;
}

int accept_client_connection(int server_socket, char* client_ip, uint16_t* client_port) {
    struct sockaddr_in client_addr;
    socklen_t addr_len = sizeof(client_addr);
    
    int client_fd = accept(server_socket, (struct sockaddr*)&client_addr, &addr_len);
    if (client_fd < 0) {
        log_message(LOG_LEVEL_ERROR, "Failed to accept connection: %s", strerror(errno));
        return -1;
    }
    
    if (client_ip) {
        inet_ntop(AF_INET, &client_addr.sin_addr, client_ip, INET_ADDRSTRLEN);
    }
    if (client_port) {
        *client_port = ntohs(client_addr.sin_port);
    }
    
    return client_fd;
}

int connect_to_server(const char* ip, int port) {
    int sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sockfd < 0) {
        log_message(LOG_LEVEL_ERROR, "Failed to create socket: %s", strerror(errno));
        return -1;
    }
    
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    
    if (inet_pton(AF_INET, ip, &addr.sin_addr) <= 0) {
        log_message(LOG_LEVEL_ERROR, "Invalid IP address: %s", ip);
        close(sockfd);
        return -1;
    }
    
    if (connect(sockfd, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        log_message(LOG_LEVEL_ERROR, "Failed to connect to %s:%d: %s", ip, port, strerror(errno));
        close(sockfd);
        return -1;
    }
    
    log_message(LOG_LEVEL_INFO, "Connected to %s:%d", ip, port);
    return sockfd;
}

int send_data(int sockfd, const void* data, size_t length) {
    size_t total_sent = 0;
    while (total_sent < length) {
        ssize_t sent = send(sockfd, (char*)data + total_sent, length - total_sent, 0);
        if (sent < 0) {
            log_message(LOG_LEVEL_ERROR, "Failed to send data: %s", strerror(errno));
            return -1;
        }
        total_sent += sent;
    }
    return 0;
}

int receive_data(int sockfd, void* data, size_t length) {
    size_t total_received = 0;
    while (total_received < length) {
        ssize_t received = recv(sockfd, (char*)data + total_received, length - total_received, 0);
        if (received < 0) {
            log_message(LOG_LEVEL_ERROR, "Failed to receive data: %s", strerror(errno));
            return -1;
        }
        if (received == 0) {
            log_message(LOG_LEVEL_WARNING, "Connection closed by peer");
            return -1;
        }
        total_received += received;
    }
    return 0;
}

void close_socket(int sockfd) {
    if (sockfd >= 0) {
        close(sockfd);
    }
}

int set_socket_timeout(int sockfd, int seconds) {
    struct timeval tv;
    tv.tv_sec = seconds;
    tv.tv_usec = 0;
    
    if (setsockopt(sockfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)) < 0) {
        log_message(LOG_LEVEL_ERROR, "Failed to set receive timeout: %s", strerror(errno));
        return -1;
    }
    
    if (setsockopt(sockfd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv)) < 0) {
        log_message(LOG_LEVEL_ERROR, "Failed to set send timeout: %s", strerror(errno));
        return -1;
    }
    
    return 0;
}
