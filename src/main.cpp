#include <iostream>
#include <sys/socket.h>   // socket(), bind(), listen(), accept()
#include <netinet/in.h>   // sockaddr_in, htons(), INADDR_ANY
#include <unistd.h>       // close(), read(), write()
#include <cstdio>         // perror()

int main() {
    // 1. Create a socket
    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd == -1) {
        perror("socket failed");
        return 1;
    }
    std::cout << "Socket created! fd = " << server_fd << std::endl;

        // 2. Fill in the address form
    sockaddr_in address{};
    address.sin_family = AF_INET;          // IPv4
    address.sin_addr.s_addr = INADDR_ANY;  // any IP on this computer
    address.sin_port = htons(8080);        // port 8080

    // Attach the socket to that address
    if (bind(server_fd, (sockaddr*)&address, sizeof(address)) == -1) 
    {
        perror("bind failed");
        return 1;
    }
    std::cout << "Bound to port 8080!" << std::endl;
    close(server_fd);
    return 0;
}