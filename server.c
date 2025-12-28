#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <pthread.h>
#include <sys/file.h>

#define PORT 1234
#define MAX_BUFFER 2048
#define USER_FILE "./data/users.txt"
#define COURSE_FILE "./data/courses.txt"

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

void safe_recv(int sock, char *buf, size_t buflen) {
    memset(buf, 0, buflen);
    int n = recv(sock, buf, buflen-1, 0);
    if (n <= 0) { buf[0] = '\0'; return; }
    buf[n] = '\0';
    buf[strcspn(buf, "\r\n")] = 0; // Remove newline
}

int main() {
    int server_sock, client_sock;
    struct sockaddr_in server_addr, client_addr;
    socklen_t addr_size;
    pthread_t tid;

    server_sock = socket(AF_INET, SOCK_STREAM, 0);
    if (server_sock < 0) { perror("Socket error"); exit(1); }

    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(PORT);
    server_addr.sin_addr.s_addr = inet_addr("127.0.0.1");
    memset(server_addr.sin_zero, '\0', sizeof(server_addr.sin_zero));

    if (bind(server_sock, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
        perror("Bind error"); exit(1);
    }

    if (listen(server_sock, 10) == 0)
        printf("Listening on port %d...\n", PORT);
    else { perror("Listen error"); exit(1); }

    while (1) {
        addr_size = sizeof(client_addr);
        client_sock = accept(server_sock, (struct sockaddr*)&client_addr, &addr_size);
        if (client_sock < 0) { perror("Accept error"); continue; }
        int *pclient = malloc(sizeof(int));
        *pclient = client_sock;
        pthread_create(&tid, NULL, client_handler, pclient);
        pthread_detach(tid);
    }
    close(server_sock);
    return 0;
}

void *client_handler(void *arg) {
    int client_sock = *(int*)arg;
    free(arg);
    char buffer[MAX_BUFFER], user_role[16], user_name[64];
    int authenticated = 0;

    while (1) {
        memset(buffer, 0, MAX_BUFFER);
        int bytes_received = recv(client_sock, buffer, MAX_BUFFER, 0);
        if (bytes_received <= 0) break;
        buffer[bytes_received] = '\0';

        if (!authenticated) {
            // AUTH:role:username:password
            char *token = strtok(buffer, ":");
            if (token && strcmp(token, "AUTH") == 0) {
                char *role = strtok(NULL, ":");
                char *username = strtok(NULL, ":");
                char *password = strtok(NULL, ":");
                if (role && username && password && authenticate(role, username, password)) {
                    authenticated = 1;
                    strncpy(user_role, role, sizeof(user_role)-1); user_role[sizeof(user_role)-1] = '\0';
                    strncpy(user_name, username, sizeof(user_name)-1); user_name[sizeof(user_name)-1] = '\0';
                    send_response(client_sock, "AUTH_SUCCESS");
                } else {
                    send_response(client_sock, "AUTH_FAIL");
                    break;
                }
            } else {
                send_response(client_sock, "AUTH_FAIL");
                break;
            }
        } else {
            // MENU:role:choice
            char *token = strtok(buffer, ":");
            if (token && strcmp(token, "MENU") == 0) {
                char *role = strtok(NULL, ":");
                char *choice_str = strtok(NULL, ":");
                int choice = (choice_str) ? atoi(choice_str) : 0;
                if (choice == 5) {
                    send_response(client_sock, "Goodbye!");
                    break;
                }
                if (strcmp(role, "admin") == 0)
                    process_admin(client_sock, choice);
                else if (strcmp(role, "student") == 0)
                    process_student(client_sock, choice, user_name);
                else if (strcmp(role, "faculty") == 0)
                    process_faculty(client_sock, choice, user_name);
                else
                    send_response(client_sock, "Unknown role.");
            } else {
                send_response(client_sock, "Unknown command");
            }
        }
        memset(buffer, 0, MAX_BUFFER);
    }
    close(client_sock);
    pthread_exit(NULL);
}

// File-based user authentication with file locking
int authenticate(const char *role, const char *username, const char *password) {
    int fd = open(USER_FILE, O_RDONLY);
    if (fd < 0) return 0;
    struct flock lock;
    lock.l_type = F_RDLCK; lock.l_whence = SEEK_SET; lock.l_start = 0; lock.l_len = 0;
    fcntl(fd, F_SETLKW, &lock);

    char line[256];
    int found = 0;
    FILE *fp = fdopen(fd, "r");
    while (fgets(line, sizeof(line), fp)) {
        char frole[16], funame[64], fpass[64];
        int active;
        if (sscanf(line, "%15[^:]:%63[^:]:%63[^:]:%d", frole, funame, fpass, &active) == 4) {
            if (strcmp(frole, role) == 0 && strcmp(funame, username) == 0 &&
                strcmp(fpass, password) == 0 && active == 1) {
                found = 1;
                break;
            }
        }
        memset(line, 0, sizeof(line));
    }
    lock.l_type = F_UNLCK;
    fcntl(fd, F_SETLK, &lock);
    fclose(fp);
    return found;
}

void send_response(int sock, const char *msg) {
    send(sock, msg, strlen(msg), 0);
}

// ADMIN 
void process_admin(int client_sock, int choice) {
    switch (choice) {
        case 1: add_user("student", client_sock); break;
        case 2: add_user("faculty", client_sock); break;
        case 3: activate_deactivate_user(client_sock); break;
        case 4: update_user(client_sock); break;
        default: send_response(client_sock, "Invalid admin choice."); break;
    }
}

void add_user(const char *role, int client_sock) {
    char buffer[MAX_BUFFER], username[64], password[64];
    memset(buffer, 0, sizeof(buffer));
    send_response(client_sock, "Enter username:");
    safe_recv(client_sock, buffer, sizeof(buffer));
    strncpy(username, buffer, sizeof(username)-1); username[sizeof(username)-1] = '\0';
    memset(buffer, 0, sizeof(buffer));

    send_response(client_sock, "Enter password:");
    safe_recv(client_sock, buffer, sizeof(buffer));
    strncpy(password, buffer, sizeof(password)-1); password[sizeof(password)-1] = '\0';
    memset(buffer, 0, sizeof(buffer));

    int fd = open(USER_FILE, O_WRONLY | O_APPEND);
    if (fd < 0) { send_response(client_sock, "File error."); return; }
    struct flock lock;
    lock.l_type = F_WRLCK; lock.l_whence = SEEK_SET; lock.l_start = 0; lock.l_len = 0;
    fcntl(fd, F_SETLKW, &lock);

    dprintf(fd, "%s:%s:%s:1\n", role, username, password);
    fsync(fd);

    lock.l_type = F_UNLCK; fcntl(fd, F_SETLK, &lock);
    close(fd);
    send_response(client_sock, "User added successfully.");
}

void activate_deactivate_user(int client_sock) {
    char buffer[MAX_BUFFER], username[64], role[16];
    memset(buffer, 0, sizeof(buffer));
    send_response(client_sock, "Enter role (student/faculty):");
    safe_recv(client_sock, buffer, sizeof(buffer));
    strncpy(role, buffer, sizeof(role)-1); role[sizeof(role)-1] = '\0';
    memset(buffer, 0, sizeof(buffer));

    send_response(client_sock, "Enter username:");
    safe_recv(client_sock, buffer, sizeof(buffer));
    strncpy(username, buffer, sizeof(username)-1); username[sizeof(username)-1] = '\0';
    memset(buffer, 0, sizeof(buffer));

    int fd = open(USER_FILE, O_RDWR);
    if (fd < 0) { send_response(client_sock, "File error."); return; }
    struct flock lock;
    lock.l_type = F_WRLCK; lock.l_whence = SEEK_SET; lock.l_start = 0; lock.l_len = 0;
    fcntl(fd, F_SETLKW, &lock);

    FILE *fp = fdopen(fd, "r+");
    char lines[100][256];
    int count = 0, found = 0;
    while (fgets(lines[count], sizeof(lines[count]), fp)) {
        char frole[16], funame[64], fpass[64];
        int active;
        sscanf(lines[count], "%15[^:]:%63[^:]:%63[^:]:%d", frole, funame, fpass, &active);
        if (strcmp(frole, role) == 0 && strcmp(funame, username) == 0) {
            found = 1;
            active = !active;
            sprintf(lines[count], "%s:%s:%s:%d\n", frole, funame, fpass, active);
        }
        count++;
    }
    if (!found) {
        lock.l_type = F_UNLCK; fcntl(fd, F_SETLK, &lock);
        fclose(fp);
        send_response(client_sock, "User not found.");
        return;
    }
    fseek(fp, 0, SEEK_SET);
    for (int i = 0; i < count; i++) fputs(lines[i], fp);
    fflush(fp);
    ftruncate(fd, ftell(fp));
    fsync(fd);
    lock.l_type = F_UNLCK; fcntl(fd, F_SETLK, &lock);
    fclose(fp);
    send_response(client_sock, "User activation status toggled.");
}

void update_user(int client_sock) {
    char buffer[MAX_BUFFER], username[64], role[16], newpass[64];
    memset(buffer, 0, sizeof(buffer));
    send_response(client_sock, "Enter role (student/faculty):");
    safe_recv(client_sock, buffer, sizeof(buffer));
    strncpy(role, buffer, sizeof(role)-1); role[sizeof(role)-1] = '\0';
    memset(buffer, 0, sizeof(buffer));

    send_response(client_sock, "Enter username:");
    safe_recv(client_sock, buffer, sizeof(buffer));
    strncpy(username, buffer, sizeof(username)-1); username[sizeof(username)-1] = '\0';
    memset(buffer, 0, sizeof(buffer));

    send_response(client_sock, "Enter new password:");
    safe_recv(client_sock, buffer, sizeof(buffer));
    strncpy(newpass, buffer, sizeof(newpass)-1); newpass[sizeof(newpass)-1] = '\0';
    memset(buffer, 0, sizeof(buffer));

    int fd = open(USER_FILE, O_RDWR);
    if (fd < 0) { send_response(client_sock, "File error."); return; }
    struct flock lock;
    lock.l_type = F_WRLCK; lock.l_whence = SEEK_SET; lock.l_start = 0; lock.l_len = 0;
    fcntl(fd, F_SETLKW, &lock);

    FILE *fp = fdopen(fd, "r+");
    char lines[100][256];
    int count = 0, found = 0;
    while (fgets(lines[count], sizeof(lines[count]), fp)) {
        char frole[16], funame[64], fpass[64];
        int active;
        sscanf(lines[count], "%15[^:]:%63[^:]:%63[^:]:%d", frole, funame, fpass, &active);
        if (strcmp(frole, role) == 0 && strcmp(funame, username) == 0) {
            found = 1;
            sprintf(lines[count], "%s:%s:%s:%d\n", frole, funame, newpass, active);
        }
        count++;
    }
    if (!found) {
        lock.l_type = F_UNLCK; fcntl(fd, F_SETLK, &lock);
        fclose(fp);
        send_response(client_sock, "User not found.");
        return;
    }
    fseek(fp, 0, SEEK_SET);
    for (int i = 0; i < count; i++) fputs(lines[i], fp);
    fflush(fp);
    ftruncate(fd, ftell(fp));
    fsync(fd);
    lock.l_type = F_UNLCK; fcntl(fd, F_SETLK, &lock);
    fclose(fp);
    send_response(client_sock, "User updated.");
}

// STUDENT 
void process_student(int client_sock, int choice, const char *username) {
    switch (choice) {
        case 1: enroll_course(client_sock, username); break;
        case 2: unenroll_course(client_sock, username); break;
        case 3: view_enrolled_courses(client_sock, username); break;
        case 4: password_change(client_sock, username, "student"); break;
        default: send_response(client_sock, "Invalid student choice."); break;
    }
}

// FACULTY 
void process_faculty(int client_sock, int choice, const char *username) {
    switch (choice) {
        case 1: add_course(client_sock, username); break;
        case 2: remove_course(client_sock, username); break;
        case 3: view_course_enrollments(client_sock, username); break;
        case 4: password_change(client_sock, username, "faculty"); break;
        default: send_response(client_sock, "Invalid faculty choice."); break;
    }
}

// COURSE MANAGEMENT
void add_course(int client_sock, const char *faculty) {
    char buffer[MAX_BUFFER], course_id[32], course_name[64], seats[8];
    memset(buffer, 0, sizeof(buffer));
    send_response(client_sock, "Enter course id:");
    safe_recv(client_sock, buffer, sizeof(buffer));
    strncpy(course_id, buffer, sizeof(course_id)-1); course_id[sizeof(course_id)-1] = '\0';
    memset(buffer, 0, sizeof(buffer));

    send_response(client_sock, "Enter course name:");
    safe_recv(client_sock, buffer, sizeof(buffer));
    strncpy(course_name, buffer, sizeof(course_name)-1); course_name[sizeof(course_name)-1] = '\0';
    memset(buffer, 0, sizeof(buffer));

    send_response(client_sock, "Enter total seats:");
    safe_recv(client_sock, buffer, sizeof(buffer));
    strncpy(seats, buffer, sizeof(seats)-1); seats[sizeof(seats)-1] = '\0';
    memset(buffer, 0, sizeof(buffer));

    int fd = open(COURSE_FILE, O_WRONLY | O_APPEND | O_CREAT, 0666);
    if (fd < 0) { send_response(client_sock, "File error."); return; }
    struct flock lock;
    lock.l_type = F_WRLCK; lock.l_whence = SEEK_SET; lock.l_start = 0; lock.l_len = 0;
    fcntl(fd, F_SETLKW, &lock);

    dprintf(fd, "%s:%s:%s:%s:\n", course_id, course_name, faculty, seats);
    fsync(fd);

    lock.l_type = F_UNLCK; fcntl(fd, F_SETLK, &lock);
    close(fd);
    send_response(client_sock, "Course added.");
}

void remove_course(int client_sock, const char *faculty) {
    char buffer[MAX_BUFFER], course_id[32];
    memset(buffer, 0, sizeof(buffer));
    send_response(client_sock, "Enter course id to remove:");
    safe_recv(client_sock, buffer, sizeof(buffer));
    strncpy(course_id, buffer, sizeof(course_id)-1); course_id[sizeof(course_id)-1] = '\0';
    memset(buffer, 0, sizeof(buffer));

    int fd = open(COURSE_FILE, O_RDWR);
    if (fd < 0) { send_response(client_sock, "File error."); return; }
    struct flock lock;
    lock.l_type = F_WRLCK; lock.l_whence = SEEK_SET; lock.l_start = 0; lock.l_len = 0;
    fcntl(fd, F_SETLKW, &lock);

    FILE *fp = fdopen(fd, "r+");
    char lines[100][256];
    int count = 0, found = 0;
    while (fgets(lines[count], sizeof(lines[count]), fp)) {
        char cid[32], cname[64], cfac[64], cseats[8], enrolled[256];
        sscanf(lines[count], "%31[^:]:%63[^:]:%63[^:]:%7[^:]:%255[^\n]", cid, cname, cfac, cseats, enrolled);
        if (strcmp(cid, course_id) == 0 && strcmp(cfac, faculty) == 0) {
            found = 1;
            continue; // skip this line
        }
        count++;
    }
    if (!found) {
        lock.l_type = F_UNLCK; fcntl(fd, F_SETLK, &lock);
        fclose(fp);
        send_response(client_sock, "Course not found or not owned by you.");
        return;
    }
    fseek(fp, 0, SEEK_SET);
    for (int i = 0; i < count; i++) fputs(lines[i], fp);
    fflush(fp);
    ftruncate(fd, ftell(fp));
    fsync(fd);
    lock.l_type = F_UNLCK; fcntl(fd, F_SETLK, &lock);
    fclose(fp);
    send_response(client_sock, "Course removed.");
}

void enroll_course(int client_sock, const char *student) {
    char buffer[MAX_BUFFER], course_id[32];
    memset(buffer, 0, sizeof(buffer));
    send_response(client_sock, "Enter course id to enroll:");
    safe_recv(client_sock, buffer, sizeof(buffer));
    strncpy(course_id, buffer, sizeof(course_id)-1); course_id[sizeof(course_id)-1] = '\0';
    memset(buffer, 0, sizeof(buffer));

    int fd = open(COURSE_FILE, O_RDWR);
    if (fd < 0) { send_response(client_sock, "File error."); return; }
    struct flock lock;
    lock.l_type = F_WRLCK; lock.l_whence = SEEK_SET; lock.l_start = 0; lock.l_len = 0;
    fcntl(fd, F_SETLKW, &lock);

    FILE *fp = fdopen(fd, "r+");
    char lines[100][256];
    int count = 0, found = 0, seats = 0;
    while (fgets(lines[count], sizeof(lines[count]), fp)) {
        char cid[32], cname[64], cfac[64], cseats[8], enrolled_list[256];
        // Initialize enrolled_list to empty in case sscanf doesn't fill it
        enrolled_list[0] = '\0';
        sscanf(lines[count], "%31[^:]:%63[^:]:%63[^:]:%7[^:]:%255[^\n]", cid, cname, cfac, cseats, enrolled_list);
        if (strcmp(cid, course_id) == 0) {
            found = 1;
            seats = atoi(cseats);
            // Check if student is already enrolled
            int already = 0, n = 0;
            char new_enrolled[256] = "";
            char enrolled_copy[256];
            strncpy(enrolled_copy, enrolled_list, sizeof(enrolled_copy)-1);
            enrolled_copy[sizeof(enrolled_copy)-1] = '\0';

            // If enrolled_list is empty, no one is enrolled yet
            if (strlen(enrolled_copy) > 0) {
                char *tok = strtok(enrolled_copy, ",");
                while (tok) {
                    if (strcmp(tok, student) == 0) already = 1;
                    if (strlen(tok) > 0) {
                        if (strlen(new_enrolled) > 0) strcat(new_enrolled, ",");
                        strcat(new_enrolled, tok);
                        n++;
                    }
                    tok = strtok(NULL, ",");
                }
            }
            if (already) {
                lock.l_type = F_UNLCK; fcntl(fd, F_SETLK, &lock);
                fclose(fp);
                send_response(client_sock, "Already enrolled.");
                return;
            }
            if (n >= seats) {
                lock.l_type = F_UNLCK; fcntl(fd, F_SETLK, &lock);
                fclose(fp);
                send_response(client_sock, "No seats available.");
                return;
            }
            // Add the new student, handle empty list correctly
            if (strlen(new_enrolled) > 0)
                snprintf(new_enrolled + strlen(new_enrolled), sizeof(new_enrolled) - strlen(new_enrolled), ",%s", student);
            else
                snprintf(new_enrolled, sizeof(new_enrolled), "%s", student);
            snprintf(lines[count], sizeof(lines[count]), "%s:%s:%s:%d:%s\n", cid, cname, cfac, seats, new_enrolled);
        }
        count++;
    }
    if (!found) {
        lock.l_type = F_UNLCK; fcntl(fd, F_SETLK, &lock);
        fclose(fp);
        send_response(client_sock, "Course not found.");
        return;
    }
    fseek(fp, 0, SEEK_SET);
    for (int i = 0; i < count; i++) fputs(lines[i], fp);
    fflush(fp);
    ftruncate(fd, ftell(fp));
    fsync(fd);
    lock.l_type = F_UNLCK; fcntl(fd, F_SETLK, &lock);
    fclose(fp);
    send_response(client_sock, "Enrolled successfully.");
}


void unenroll_course(int client_sock, const char *student) {
    char buffer[MAX_BUFFER], course_id[32];
    memset(buffer, 0, sizeof(buffer));
    send_response(client_sock, "Enter course id to unenroll:");
    safe_recv(client_sock, buffer, sizeof(buffer));
    strncpy(course_id, buffer, sizeof(course_id)-1); course_id[sizeof(course_id)-1] = '\0';
    memset(buffer, 0, sizeof(buffer));

    int fd = open(COURSE_FILE, O_RDWR);
    if (fd < 0) { send_response(client_sock, "File error."); return; }
    struct flock lock;
    lock.l_type = F_WRLCK; lock.l_whence = SEEK_SET; lock.l_start = 0; lock.l_len = 0;
    fcntl(fd, F_SETLKW, &lock);

    FILE *fp = fdopen(fd, "r+");
    char lines[100][256];
    int count = 0, found = 0, changed = 0;
    while (fgets(lines[count], sizeof(lines[count]), fp)) {
        char cid[32], cname[64], cfac[64], cseats[8], enrolled_list[256];
        enrolled_list[0] = '\0';
        sscanf(lines[count], "%31[^:]:%63[^:]:%63[^:]:%7[^:]:%255[^\n]", cid, cname, cfac, cseats, enrolled_list);
        if (strcmp(cid, course_id) == 0) {
            found = 1;
            char new_enrolled[256] = "";
            char enrolled_copy[256];
            strncpy(enrolled_copy, enrolled_list, sizeof(enrolled_copy)-1);
            enrolled_copy[sizeof(enrolled_copy)-1] = '\0';

            int first = 1, was_enrolled = 0;
            if (strlen(enrolled_copy) > 0) {
                char *tok = strtok(enrolled_copy, ",");
                while (tok) {
                    if (strcmp(tok, student) != 0) {
                        if (!first) strcat(new_enrolled, ",");
                        strcat(new_enrolled, tok);
                        first = 0;
                    } else {
                        was_enrolled = 1;
                    }
                    tok = strtok(NULL, ",");
                }
            }
            if (!was_enrolled) {
                lock.l_type = F_UNLCK; fcntl(fd, F_SETLK, &lock);
                fclose(fp);
                send_response(client_sock, "Not enrolled in this course.");
                return;
            }
            snprintf(lines[count], sizeof(lines[count]), "%s:%s:%s:%s:%s\n", cid, cname, cfac, cseats, new_enrolled);
            changed = 1;
        }
        count++;
    }
    if (!found) {
        lock.l_type = F_UNLCK; fcntl(fd, F_SETLK, &lock);
        fclose(fp);
        send_response(client_sock, "Course not found.");
        return;
    }
    if (!changed) {
        lock.l_type = F_UNLCK; fcntl(fd, F_SETLK, &lock);
        fclose(fp);
        send_response(client_sock, "Not enrolled in this course.");
        return;
    }
    fseek(fp, 0, SEEK_SET);
    for (int i = 0; i < count; i++) fputs(lines[i], fp);
    fflush(fp);
    ftruncate(fd, ftell(fp));
    fsync(fd);
    lock.l_type = F_UNLCK; fcntl(fd, F_SETLK, &lock);
    fclose(fp);
    send_response(client_sock, "Unenrolled successfully.");
}


void view_enrolled_courses(int client_sock, const char *student) {
    int fd = open(COURSE_FILE, O_RDONLY);
    if (fd < 0) { send_response(client_sock, "File error."); return; }
    struct flock lock;
    lock.l_type = F_RDLCK; lock.l_whence = SEEK_SET; lock.l_start = 0; lock.l_len = 0;
    fcntl(fd, F_SETLKW, &lock);

    FILE *fp = fdopen(fd, "r");
    char line[256], msg[MAX_BUFFER] = "";
    while (fgets(line, sizeof(line), fp)) {
        char cid[32], cname[64], cfac[64], cseats[8], enrolled_list[256];
        sscanf(line, "%31[^:]:%63[^:]:%63[^:]:%7[^:]:%255[^\n]", cid, cname, cfac, cseats, enrolled_list);
        char *tok = strtok(enrolled_list, ",");
        while (tok) {
            if (strcmp(tok, student) == 0) {
                char tmp[256];
                snprintf(tmp, sizeof(tmp), "%s (%s)\n", cname, cid);
                strcat(msg, tmp);
                break;
            }
            tok = strtok(NULL, ",");
        }
        memset(line, 0, sizeof(line));
    }
    lock.l_type = F_UNLCK; fcntl(fd, F_SETLK, &lock);
    fclose(fp);
    if (strlen(msg) == 0) send_response(client_sock, "No enrolled courses.");
    else send_response(client_sock, msg);
}

void view_course_enrollments(int client_sock, const char *faculty) {
    int fd = open(COURSE_FILE, O_RDONLY);
    if (fd < 0) { send_response(client_sock, "File error."); return; }
    struct flock lock;
    lock.l_type = F_RDLCK; lock.l_whence = SEEK_SET; lock.l_start = 0; lock.l_len = 0;
    fcntl(fd, F_SETLKW, &lock);

    FILE *fp = fdopen(fd, "r");
    char line[256], msg[MAX_BUFFER] = "";
    while (fgets(line, sizeof(line), fp)) {
        char cid[32], cname[64], cfac[64], cseats[8], enrolled_list[256];
        enrolled_list[0] = '\0'; // <-- THIS FIXES YOUR BUG
        sscanf(line, "%31[^:]:%63[^:]:%63[^:]:%7[^:]:%255[^\n]", cid, cname, cfac, cseats, enrolled_list);
        if (strcmp(cfac, faculty) == 0) {
            char tmp[256];
            snprintf(tmp, sizeof(tmp), "%s (%s): %s\n", cname, cid, enrolled_list);
            strcat(msg, tmp);
        }
    }
    lock.l_type = F_UNLCK; fcntl(fd, F_SETLK, &lock);
    fclose(fp);
    if (strlen(msg) == 0) send_response(client_sock, "No courses or enrollments.");
    else send_response(client_sock, msg);
}


void password_change(int client_sock, const char *username, const char *role) {
    char buffer[MAX_BUFFER], newpass[64];
    memset(buffer, 0, sizeof(buffer));
    send_response(client_sock, "Enter new password:");
    safe_recv(client_sock, buffer, sizeof(buffer));
    strncpy(newpass, buffer, sizeof(newpass)-1); newpass[sizeof(newpass)-1] = '\0';
    memset(buffer, 0, sizeof(buffer));

    int fd = open(USER_FILE, O_RDWR);
    if (fd < 0) { send_response(client_sock, "File error."); return; }
    struct flock lock;
    lock.l_type = F_WRLCK; lock.l_whence = SEEK_SET; lock.l_start = 0; lock.l_len = 0;
    fcntl(fd, F_SETLKW, &lock);

    FILE *fp = fdopen(fd, "r+");
    char lines[100][256];
    int count = 0, found = 0;
    while (fgets(lines[count], sizeof(lines[count]), fp)) {
        char frole[16], funame[64], fpass[64];
        int active;
        sscanf(lines[count], "%15[^:]:%63[^:]:%63[^:]:%d", frole, funame, fpass, &active);
        if (strcmp(frole, role) == 0 && strcmp(funame, username) == 0) {
            found = 1;
            sprintf(lines[count], "%s:%s:%s:%d\n", frole, funame, newpass, active);
        }
        count++;
    }
    if (!found) {
        lock.l_type = F_UNLCK; fcntl(fd, F_SETLK, &lock);
        fclose(fp);
        send_response(client_sock, "User not found.");
        return;
    }
    fseek(fp, 0, SEEK_SET);
    for (int i = 0; i < count; i++) fputs(lines[i], fp);
    fflush(fp);
    ftruncate(fd, ftell(fp));
    fsync(fd);
    lock.l_type = F_UNLCK; fcntl(fd, F_SETLK, &lock);
    fclose(fp);
    send_response(client_sock, "Password changed.");
}
