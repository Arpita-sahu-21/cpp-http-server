#include <iostream>
#include <string>
#include <fstream>        // ifstream: read files
#include <sstream>        // stringstream: load a whole file into a string
#include <sys/socket.h>   // socket(), bind(), listen(), accept(), setsockopt()
#include <sys/time.h>     // timeval
#include <netinet/in.h>   // sockaddr_in, htons(), INADDR_ANY
#include <unistd.h>       // read(), write(), close()
#include <cstdio>         // perror()

// Pick the right Content-Type based on the file extension
std::string get_content_type(const std::string& file_path) {
    size_t dot = file_path.rfind('.');
    if (dot == std::string::npos) return "application/octet-stream";

    std::string ext = file_path.substr(dot);
    if (ext == ".html") return "text/html";
    if (ext == ".css")  return "text/css";
    if (ext == ".js")   return "application/javascript";
    if (ext == ".png")  return "image/png";
    if (ext == ".jpg" || ext == ".jpeg") return "image/jpeg";
    if (ext == ".gif")  return "image/gif";
    if (ext == ".svg")  return "image/svg+xml";
    if (ext == ".ico")  return "image/x-icon";
    if (ext == ".txt")  return "text/plain";
    return "application/octet-stream";
}

// NEW: build and send a complete HTTP response in one place
void send_response(int client_fd, const std::string& status,
                   const std::string& content_type, const std::string& body) {
    std::string response =
        "HTTP/1.1 " + status + "\r\n"
        "Content-Type: " + content_type + "\r\n"
        "Content-Length: " + std::to_string(body.size()) + "\r\n"
        "Connection: close\r\n"
        "\r\n" +
        body;
    write(client_fd, response.c_str(), response.size());
}

int main() {
    // 1. Create the listening socket
    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd == -1) {
        perror("socket failed");
        return 1;
    }

    // Allow reusing the port right away after restarting
    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    // 2. Bind to port 8080 on all network interfaces
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    address.sin_port = htons(8080);

    if (bind(server_fd, (sockaddr*)&address, sizeof(address)) == -1) {
        perror("bind failed");
        return 1;
    }

    // 3. Start listening (queue of up to 5 waiting clients)
    if (listen(server_fd, 5) == -1) {
        perror("listen failed");
        return 1;
    }
    std::cout << "Server running on http://localhost:8080" << std::endl;

    // 4. Serve clients forever, one at a time
    while (true) {
        int client_fd = accept(server_fd, nullptr, nullptr);
        if (client_fd == -1) {
            perror("accept failed");
            continue;
        }

        // Don't wait forever: give up on silent clients after 5 seconds
        timeval timeout{};
        timeout.tv_sec = 5;
        setsockopt(client_fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

        // 5. Read the request
        char buffer[4096];
        ssize_t bytes = read(client_fd, buffer, sizeof(buffer));
        if (bytes <= 0) {                       // NEW: silent, timed out, or hung up
            close(client_fd);
            continue;
        }

        // 6. Extract the path (between the 1st and 2nd space)
        std::string request(buffer, bytes);
        size_t first_space = request.find(' ');
        size_t second_space = (first_space == std::string::npos)
                              ? std::string::npos
                              : request.find(' ', first_space + 1);

        // NEW: reject anything that doesn't look like "METHOD /path VERSION"
        if (first_space == std::string::npos || second_space == std::string::npos) {
            send_response(client_fd, "400 Bad Request", "text/html",
                          "<h1>400 - Bad Request</h1>");
            close(client_fd);
            continue;
        }

        std::string path = request.substr(first_space + 1,
                                          second_space - first_space - 1);
        std::cout << ">>> Path: " << path << std::endl;

        // NEW: a valid path must start with "/"
        if (path.empty() || path[0] != '/') {
            send_response(client_fd, "400 Bad Request", "text/html",
                          "<h1>400 - Bad Request</h1>");
            close(client_fd);
            continue;
        }

        // SECURITY: block path traversal ("../" tricks)
        if (path.find("..") != std::string::npos) {
            send_response(client_fd, "403 Forbidden", "text/html",
                          "<h1>403 - Forbidden</h1>");
            close(client_fd);
            continue;
        }

        // 7. Turn the path into a file name inside public/
        std::string file_path = (path == "/") ? "public/index.html"
                                              : "public" + path;

        // 8. Send the file, or a 404 page
        std::ifstream file(file_path, std::ios::binary);
        if (file) {
            std::stringstream contents;
            contents << file.rdbuf();
            send_response(client_fd, "200 OK", get_content_type(file_path),
                          contents.str());
        } else {
            send_response(client_fd, "404 Not Found", "text/html",
                          "<h1>404 - Page not found</h1>");
        }

        close(client_fd);
    }

    close(server_fd);
    return 0;
}