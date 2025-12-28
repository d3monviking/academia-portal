# Academia Portal with File Locking and Socket Programming

## Introduction

This project implements a simple **academia** portal that allows administrators, faculty, and students to manage users and courses over a network.  
It is built in C using TCP socket programming for client–server communication, file operations for persistent storage, and file locking for safe concurrent access.

## Features

### User Management

- Admin can add student and faculty users.  
- Admin can activate or deactivate user accounts.  
- Admin can update user passwords.  
- All users can change their own password.

### Course Management

- Faculty can add new courses they own.  
- Faculty can remove courses they own.  
- Faculty can view enrollments in their courses.  
- Students can enrol in available courses.  
- Students can unenroll from courses.  
- Students can view their enrolled courses.

### Authentication

- All users must log in with their role, username, and password.  
- Only active users (status = 1) are allowed to log in.

## Implementation Details

### Client–Server Communication

- The server listens on a TCP socket for incoming client connections.  
- Each client connects to the server using a TCP socket and exchanges synchronous, text-based requests and responses.  
- The server uses POSIX threads (`pthread_create`) to handle multiple clients concurrently, with one thread per client connection.

### File Operations

- User data is stored in `users.txt` with format: `role:username:password:active`.  
- Course data is stored in `courses.txt` with format: `courseid:coursename:faculty:seats:student1,student2,...`.  
- Low-level file operations use `open()`, `read()`, `write()`, `close()`, `lseek()`.  
- Higher-level file operations use `fopen()`, `fgets()`, `fputs()`, `fflush()`, `ftruncate()`.

### File Locking (Synchronization)

- File locks are used to prevent race conditions and data corruption when multiple clients access or modify the same files.  
- Advisory file locks are implemented using `fcntl()` with `F_RDLCK` for read locks and `F_WRLCK` for write locks.  
- Locks are acquired before file access and released after changes are flushed and files are closed.

### Multithreading

- The server uses a multi-threaded design where each client is handled in a separate thread.  
- This allows many clients to interact with the system simultaneously without blocking each other.

## Design Choices

- Sockets provide robust client–server communication over a network and support multiple concurrent users.  
- Simple file-based storage keeps the system portable and easy to deploy without a database.  
- File locking ensures consistency when concurrent updates to user and course data occur.  
- Multithreading improves responsiveness by allowing concurrent request handling.

## Error Handling and Data Integrity

- All file operations check for error conditions such as missing files or permission issues.  
- File locks prevent simultaneous writes that could corrupt shared data.  
- Buffers are cleared before use to avoid stale content, and data is flushed with files truncated to remove leftover data.

## Core Server Functions

Key functions in `server.c` include the following declarations.
```
void *client_handler(void *arg);
int authenticate(const char *role, const char *username, const char *password);
void process_admin(int client_sock, int choice);
void process_student(int client_sock, int choice, const char *username);
void process_faculty(int client_sock, int choice, const char *username);
void send_response(int sock, const char *msg);
void add_user(const char *role, int client_sock);
void update_user(int client_sock);
void activate_deactivate_user(int client_sock);
void add_course(int client_sock, const char *faculty);
void remove_course(int client_sock, const char *faculty);
void enroll_course(int client_sock, const char *student);
void unenroll_course(int client_sock, const char *student);
void view_enrolled_courses(int client_sock, const char *student);
void view_course_enrollments(int client_sock, const char *faculty);
void password_change(int client_sock, const char *username, const char *role);
```
The `client_handler` function manages authentication and routes menu-based commands to the appropriate handlers based on the user role and selected option.

## How to Run

1. Open the `Academia` directory in a terminal.  
2. Run the following command to build the project:  
```
make
```
3. This will generate the `server` and `client` executables.  
4. Start the server in one terminal:  
```
./server
```
5. Start the client in another terminal:  
```
./client
```
6. The program supports multithreading, so multiple clients can be run from different terminals at the same time.

### Dummy Credentials

Use these credentials for testing.

- Admin: `username = admin1`, `password = adminpass`  
- Student: `username = student1`, `password = studpass`  
- Faculty: `username = faculty1`, `password = facpass`
