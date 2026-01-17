#ifndef NETWORK_H
#define NETWORK_H

#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

// Create a server socket that listens on the specified port
int create_server_socket(int port);

// Accept a client connection
int accept_client_connection(int server_socket, char* client_ip, uint16_t* client_port);

// Connect to a server
int connect_to_server(const char* ip, int port);

// Send data over socket
int send_data(int sockfd, const void* data, size_t length);

// Receive data from socket
int receive_data(int sockfd, void* data, size_t length);

// Close socket safely
void close_socket(int sockfd);

// Set socket timeout
int set_socket_timeout(int sockfd, int seconds);

#endif // NETWORK_H
