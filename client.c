#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define MAX_BUFFER 2048
#define PORT 1234

void clear_input_buffer() {
    int c; while ((c = getchar()) != '\n' && c != EOF);
}

void print_menu(const char *role) {
    if (strcmp(role, "admin") == 0) {
        printf("\nAdmin Menu:\n");
        printf("1. Add Student\n2. Add Faculty\n3. Activate/Deactivate Student\n4. Update Student/Faculty details\n5. Exit\n");
    } else if (strcmp(role, "student") == 0) {
        printf("\nStudent Menu:\n");
        printf("1. Enroll to new Courses\n2. Unenroll from already enrolled Courses\n3. View enrolled Courses\n4. Password Change\n5. Exit\n");
    } else if (strcmp(role, "faculty") == 0) {
        printf("\nFaculty Menu:\n");
        printf("1. Add new Course\n2. Remove offered Course\n3. View enrollments in Courses\n4. Password Change\n5. Exit\n");
    }
}

void send_text(int sock, char *buf) {
    fgets(buf, MAX_BUFFER, stdin); buf[strcspn(buf, "\n")] = 0;
    send(sock, buf, strlen(buf), 0);
}

// Handles multi-step server prompts (e.g. add user, add course, etc.)
void handle_multistep(int sock) {
    char buffer[MAX_BUFFER];
    while (1) {
        memset(buffer, 0, sizeof(buffer));
        int n = recv(sock, buffer, sizeof(buffer), 0);
        if (n <= 0) break;
        buffer[n] = '\0';
        printf("Server: %s\n", buffer);
        // If the server response is a prompt, send input; else, break
        if (strncmp(buffer, "Enter", 5) == 0) {
            send_text(sock, buffer);
        } else {
            break;
        }
    }
}

int main() {
    int sock;
    struct sockaddr_in server_addr;
    char buffer[MAX_BUFFER];
    char role[16], username[64], password[64];
    int choice;

    if ((sock = socket(AF_INET, SOCK_STREAM, 0)) < 0) { perror("Socket error"); exit(EXIT_FAILURE); }
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(PORT);
    inet_pton(AF_INET, "127.0.0.1", &server_addr.sin_addr);

    if (connect(sock, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("Connection Failed"); exit(EXIT_FAILURE);
    }

    printf("Enter role (admin/student/faculty): ");
    fgets(role, sizeof(role), stdin); role[strcspn(role, "\n")] = 0;
    printf("Enter username: ");
    fgets(username, sizeof(username), stdin); username[strcspn(username, "\n")] = 0;
    printf("Enter password: ");
    fgets(password, sizeof(password), stdin); password[strcspn(password, "\n")] = 0;

    snprintf(buffer, sizeof(buffer), "AUTH:%s:%s:%s", role, username, password);
    send(sock, buffer, strlen(buffer), 0);
    memset(buffer, 0, sizeof(buffer));
    recv(sock, buffer, sizeof(buffer), 0);

    if (strcmp(buffer, "AUTH_SUCCESS") != 0) {
        printf("Authentication failed. Exiting.\n");
        close(sock); return 1;
    }
    printf("Login successful!\n");

    while (1) {
        print_menu(role);
        printf("Enter your choice: ");
        scanf("%d", &choice); clear_input_buffer();
        if (choice == 5) { printf("Exiting...\n"); break; }
        snprintf(buffer, sizeof(buffer), "MENU:%s:%d", role, choice);
        send(sock, buffer, strlen(buffer), 0);

        // Determine if this menu choice requires multi-step input
        int multistep = 0;
        if (strcmp(role, "admin") == 0 && (choice >= 1 && choice <= 4)) multistep = 1;
        if (strcmp(role, "student") == 0 && (choice == 1 || choice == 2 || choice == 4)) multistep = 1;
        if (strcmp(role, "faculty") == 0 && (choice == 1 || choice == 2 || choice == 4)) multistep = 1;

        if (multistep) {
            handle_multistep(sock);
        } else {
            memset(buffer, 0, sizeof(buffer));
            int n = recv(sock, buffer, sizeof(buffer), 0);
            if (n > 0) {
                buffer[n] = '\0';
                printf("Server: %s\n", buffer);
            }
        }
    }
    close(sock);
    return 0;
}
