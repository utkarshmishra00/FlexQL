#include <iostream>
#include <thread>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include "../network/protocol.h"
#include "../parser/parser.h"
#include "../storage/engine.h"
#include "../concurrency/thread_pool.h"

using namespace flexql::concurrency;

// Pass the database by reference to the worker
void handle_client(int client_fd, Database& db) {
    std::cout << "[Server] Client connected.\n";
    std::string msg;
    
    while (read_message(client_fd, msg)) {
        if (msg == "PING") {
            send_message(client_fd, "PONG");
            continue;
        } 
        
        try {
            // Parse...
            Lexer lexer(msg);
            Parser parser(lexer.tokenize());
            AST ast = parser.parse();

            // Execute the query, passing BOTH the parsed AST and the raw string message
            std::string result = db.execute(ast, msg);
            send_message(client_fd, result);

        } catch (const std::exception& e) {
            send_message(client_fd, std::string("ERROR: ") + e.what());
        }
    }
    close(client_fd);
}

int main() {
    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    address.sin_port = htons(8080);
    bind(server_fd, (struct sockaddr*)&address, sizeof(address));
    listen(server_fd, 50); 
    std::cout << "[Server] FlexQL listening on port 8080...\n";

    Database db(1000);

    // Initialize the Thread Pool with an appropriate number of workers
    // (e.g., 4, 8, or 16 depending on your CPU cores)
    ThreadPool pool(8); 

    while (true) {
        int client_fd = accept(server_fd, nullptr, nullptr);
        if (client_fd >= 0) {
            
            // Push the client handling task into the queue
            // We capture client_fd by value, and db by reference
            pool.enqueue([client_fd, &db]() {
                handle_client(client_fd, db);
            });
            
        }
    }
    
    return 0;
}