#include <iostream>
#include <sys/socket.h>   // socket(), bind(), listen(), accept()
#include <netinet/in.h>   // sockaddr_in, htons(), INADDR_ANY
#include <unistd.h>       // close(), read(), write()
#include <cstdio>
#include <string> 
#include <fstream>   // to open and read files
#include <sstream>   // to load a whole file into a string       // perror

int main() {
    // 1. Create a socket
    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd == -1) {
        perror("socket failed");
        return 1;
    }
    std::cout << "Socket created! fd = " << server_fd << std::endl;

        // Allow reusing the port right away after restarting
    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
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

        // 3. Turn the ringer on
    if (listen(server_fd, 5) == -1) {
        perror("listen failed");
        return 1;
    }
    std::cout << "Listening for connections..." << std::endl;

        // 4. Wait for a call and pick up
        // 4. Serve clients forever
    while (true) {
        int client_fd = accept(server_fd, nullptr, nullptr);
        if (client_fd == -1) {
            perror("accept failed");
            continue;   // skip this one, wait for the next client
        }
        std::cout << "Client connected! client_fd = " << client_fd << std::endl;

        
        // 5. Read the browser's request
        char buffer[4096];

        ssize_t bytes = read(client_fd, buffer, sizeof(buffer));
        if (bytes > 0) {
            std::cout << "Request:\n";
            std::cout.write(buffer, bytes);

            std::string request(buffer, bytes);                                    // NEW
            size_t first_space = request.find(' ');                                // NEW
            size_t second_space = request.find(' ', first_space + 1);              // NEW
            std::string path = request.substr(first_space + 1,                     // NEW
                                              second_space - first_space - 1);     // NEW
            std::cout << ">>> Path: " << path << std::endl;

                        // SECURITY: block path traversal ("../" tricks)
            if (path.find("..") != std::string::npos) {
                std::string body = "<h1>403 - Forbidden</h1>";
                std::string response =
                    "HTTP/1.1 403 Forbidden\r\n"
                    "Content-Type: text/html\r\n"
                    "Content-Length: " + std::to_string(body.size()) + "\r\n"
                    "Connection: close\r\n"
                    "\r\n" + body;
                write(client_fd, response.c_str(), response.size());
                close(client_fd);
                continue;   // skip the rest, wait for the next client
            }

            // 6. Send an HTTP response
                        // 6. Pick the page based on the path
                        // 6. Turn the path into a file name
            std::string file_path;
            if (path == "/") {
                file_path = "public/index.html";   // home page
            } else {
                file_path = "public" + path;       // e.g. "/about.html" → "public/about.html"
            }

            // 7. Try to open the file
            std::string status;
            std::string body;
            std::ifstream file(file_path);

            if (file) {
                // Found it: read the whole file into body
                std::stringstream contents;
                contents << file.rdbuf();
                body = contents.str();
                status = "200 OK";
            } else {
                // Not found
                body = "<h1>404 - Page not found</h1>";
                status = "404 Not Found";
            }

            // 7. Send the HTTP response
            std::string response =
                "HTTP/1.1 " + status + "\r\n"

                "Content-Type: text/html\r\n"
                "Content-Length: " + std::to_string(body.size()) + "\r\n"
                "Connection: close\r\n"
                "\r\n" +
                body;

            write(client_fd, response.c_str(), response.size());
        }

        close(client_fd);   // hang up with THIS client, go back to waiting
    }   // hang up with this client

    close(server_fd);
    return 0;
}