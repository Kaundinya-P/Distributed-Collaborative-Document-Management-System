#ifndef HEARTBEAT_H
#define HEARTBEAT_H

// Initialize heartbeat monitoring system
int init_heartbeat_monitor();

// Start heartbeat monitoring thread
int start_heartbeat_monitor();

// Stop heartbeat monitoring
void stop_heartbeat_monitor();

// Cleanup
void cleanup_heartbeat_monitor();

#endif // HEARTBEAT_H
