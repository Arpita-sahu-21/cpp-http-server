#include <iostream>
#include <string>
#include <fstream>        // ifstream: read files
#include <sstream>        // stringstream: load a whole file into a string
#include <chrono>         // NEW: measure how long a request takes
#include <ctime>          // NEW: current date and time for the log
#include <sys/socket.h>   // socket(), bind(), listen(), accept(), setsockopt()
#include <sys/time.h>     // timeval
#include <netinet/in.h>   // sockaddr_in, htons(), INADDR_ANY
#include <arpa/inet.h>    // inet_ntop()
#include <unistd.h>       // read(), write(), close()
#include <cstdio> 
#include <iomanip>   
#include <thread>
#include <mutex>  
#include <queue>              // std::queue
#include <condition_variable> // std::condition_variable
#include <vector>             // std::vector        // std::mutex, std::lock_guard         // std::thread     // perror()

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

// Build and send a complete HTTP response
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

// NEW: current time as text, e.g. "2026-12-21 00:35:10"
std::string current_time() {
    std::time_t now = std::time(nullptr);
    char text[20];
    std::strftime(text, sizeof(text), "%Y-%m-%d %H:%M:%S", std::localtime(&now));
    return text;
}

// NEW: handle one client from start to finish.
// Fills in `path` and returns the status that was sent (for the log).
std::string handle_client(int client_fd, std::string& path) {
    // Read the request
    char buffer[4096];
    ssize_t bytes = read(client_fd, buffer, sizeof(buffer));
    if (bytes <= 0) {
        return "(no request: timeout or closed)";
    }

    // Extract the path (between the 1st and 2nd space)
    std::string request(buffer, bytes);
    size_t first_space = request.find(' ');
    size_t second_space = (first_space == std::string::npos)
                          ? std::string::npos
                          : request.find(' ', first_space + 1);

    if (first_space == std::string::npos || second_space == std::string::npos) {
        send_response(client_fd, "400 Bad Request", "text/html",
                      "<h1>400 - Bad Request</h1>");
        return "400 Bad Request";
    }

    path = request.substr(first_space + 1, second_space - first_space - 1);

    if (path.empty() || path[0] != '/') {
        send_response(client_fd, "400 Bad Request", "text/html",
                      "<h1>400 - Bad Request</h1>");
        return "400 Bad Request";
    }

    // SECURITY: block path traversal ("../" tricks)
    if (path.find("..") != std::string::npos) {
        send_response(client_fd, "403 Forbidden", "text/html",
                      "<h1>403 - Forbidden</h1>");
        return "403 Forbidden";
    }

    // Turn the path into a file name inside public/
    std::string file_path = (path == "/") ? "public/index.html"
                                          : "public" + path;

    // Send the file, or a 404 page
    std::ifstream file(file_path, std::ios::binary);
    if (!file) {
        send_response(client_fd, "404 Not Found", "text/html",
                      "<h1>404 - Page not found</h1>");
        return "404 Not Found";
    }

    std::stringstream contents;
    contents << file.rdbuf();
    send_response(client_fd, "200 OK", get_content_type(file_path), contents.str());
    return "200 OK";
}

// Only one thread may print to the log at a time
std::mutex log_mutex;

// Runs in its own thread: serve one client from start to finish, then log it
void serve_client(int client_fd, std::string client_ip) {
    // Don't wait forever: give up on silent clients after 5 seconds
    timeval timeout{};
    timeout.tv_sec = 5;
    setsockopt(client_fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

    auto start = std::chrono::steady_clock::now();

    std::string path = "-";
    std::string status = handle_client(client_fd, path);
    close(client_fd);

    auto end = std::chrono::steady_clock::now();
    double ms = std::chrono::duration<double, std::milli>(end - start).count();

    std::lock_guard<std::mutex> lock(log_mutex);     // NEW: take the key 🔑
    std::cout << "[" << current_time() << "] " << client_ip
              << " " << path << " -> " << status
              << " (" << std::fixed << std::setprecision(2) << ms << " ms)" << std::endl;
}       

// key given back // ---------- Thread pool ----------
std::queue<std::pair<int, std::string>> client_queue;  // waiting clients: (fd, ip)
std::mutex queue_mutex;                                 // 🔒 protects the queue
std::condition_variable queue_cv;                       // 🔔 the doorbell

// Each worker runs this forever: wait for a client, serve it, repeat
void worker_loop() {
    while (true) {
        std::pair<int, std::string> client;
        {
            std::unique_lock<std::mutex> lock(queue_mutex);              // take the key 🔒
            queue_cv.wait(lock, [] { return !client_queue.empty(); });  // sleep 😴 until there's work
            client = client_queue.front();                              // take the first client
            client_queue.pop();
        }                                                               // key returned here 🔓
        serve_client(client.first, client.second);                      // serve OUTSIDE the lock
    }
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

        // Hire a fixed team of workers once, at startup
    const int NUM_WORKERS = 4;
    std::vector<std::thread> workers;
    for (int i = 0; i < NUM_WORKERS; i++) {
        workers.emplace_back(worker_loop);
    }
    std::cout << "Thread pool started with " << NUM_WORKERS << " workers" << std::endl;

    // 4. Serve clients forever, one at a time
        while (true) {
        sockaddr_in client_addr{};
        socklen_t client_len = sizeof(client_addr);
        int client_fd = accept(server_fd, (sockaddr*)&client_addr, &client_len);
        if (client_fd == -1) {
            perror("accept failed");
            continue;
        }

        char client_ip[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &client_addr.sin_addr, client_ip, sizeof(client_ip));

        // Put the client in the queue and ring the doorbell
        {
            std::lock_guard<std::mutex> lock(queue_mutex);
            client_queue.push({client_fd, std::string(client_ip)});
        }
        queue_cv.notify_one();
    }
    close(server_fd);
    return 0;
}