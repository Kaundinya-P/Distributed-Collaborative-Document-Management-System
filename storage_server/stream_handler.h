#ifndef STREAM_HANDLER_H
#define STREAM_HANDLER_H

// Stream file content word by word
int stream_file(int client_socket, const char* filename);

// Set data directory
void stream_set_data_dir(const char* data_dir);

#endif // STREAM_HANDLER_H
