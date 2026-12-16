#include <iostream>
#include <sys/socket.h>   // socket(), connect()
#include <netinet/in.h>   // sockaddr_in, htons()
#include <arpa/inet.h>    // inet_pton()
#include <unistd.h>       // read(), write(), close()
#include <cstdio>         // perror()
#include <cstring>        // strlen()

int main() {
    // 1. Get a phone
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock == -1) {
        perror("socket failed");
        return 1;
    }

    // 2. Write down the server's address (who we're calling)
    sockaddr_in server{};
    server.sin_family = AF_INET;
    server.sin_port = htons(8080);
    inet_pton(AF_INET, "127.0.0.1", &server.sin_addr);

    // 3. Make the call
    if (connect(sock, (sockaddr*)&server, sizeof(server)) == -1) {
        perror("connect failed");
        return 1;
    }
    std::cout << "Connected to server!" << std::endl;

    // 4. Say something
    const char* msg = "Hello from my C++ client!\n";
    write(sock, msg, strlen(msg));

    // 5. Listen to the reply
    char buffer[1024];
    ssize_t bytes = read(sock, buffer, sizeof(buffer));
    if (bytes > 0) {
        std::cout << "Server replied: ";
        std::cout.write(buffer, bytes);
    }

    // 6. Hang up
    close(sock);
    return 0;
}