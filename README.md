# Distributed Collaborative Document Management System

## Overview

Designed and implemented a Google Docs-like distributed text document
system with a central name server and multiple storage servers. The
system supports concurrent multi-user access, fine-grained
sentence-level locking,, access control, TCP-based communication, fault
tolerance and efficient metadata management

------------------------------------------------------------------------

## System Architecture

The system is composed of the following core components:

### 1. User Clients:

-   Represent the users interacting with the system.
-   Provide the interface for performing operations on files.
-   Multiple clients may run concurrently, and all are able to interact
    with the system simultaneously.

### 2. Name Server:

-   Acts as the central coordinator of the system.
-   Handles all communication between clients and storage servers.
-   Maintains the mapping between file names and their storage
    locations.
-   Ensures efficient and correct access to files across the system.

### 3. Storage Servers:

-   Responsible for storing and retrieving file data.
-   Ensure durability, persistence, and efficient access to files.
-   Support concurrent access by multiple clients, including both reads
    and writes.

At any point, there would be a single instance of the Name Server
running, to which multiple instances of Storage Servers and User Clients
can connect. The User Clients and Storage Servers can disconnect and
reconnect at any time, and the system handles these events gracefully.

------------------------------------------------------------------------

## System Requirements Supported

The system supports the following requirements:

1.  Data Persistance
2.  Access Control
3.  Logging
4.  Error Handling
5.  Efficient Search

------------------------------------------------------------------------

## User Functionalities

The following are the user functionalities:

1.  View files
2.  Create a file
3.  Read a file
4.  Write to a file
5.  Undo changes
6.  Get file info
7.  Delete a file
8.  Stream Content
9.  List users
10. Grant/remove access
11. Executable File
12. Hierarchial Folder Structure
13. Checkpoints
14. Version Control
15. Fault tolerance

------------------------------------------------------------------------

## Reference

Please refer to this link for descriptions of all the system
requirements and functionalities:

https://karthikv1392.github.io/cs3301_osn/course_project/

------------------------------------------------------------------------

## Instructions to Run

``` bash
make clean
make all
./bin/name_server 8080
./bin/storage_server <ip> 8080 <ss_id> (give unique id)
./bin/client <ip> 8080
```

------------------------------------------------------------------------

## Additonal Commands to Run

``` bash
sudo ufw allow 8080/tcp
sudo ufw allow 8081/tcp
sudo ufw allow 9001:9010/tcp
```
