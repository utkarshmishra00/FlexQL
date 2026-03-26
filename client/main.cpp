#include <iostream>
#include <string>
#include "../include/flexql.h"

// --- NEW: A callback function specifically for the CLI REPL to print rows ---
int repl_callback(void *data, int argc, char **argv, char **azColName) {
    for(int i = 0; i < argc; i++) {
        std::cout << azColName[i] << "\t| " << (argv[i] ? argv[i] : "NULL") << "\t| ";
    }
    std::cout << "\n";
    return 0;
}

int main() {
    FlexQL* db = nullptr;
    
    // --- FIX 1: Updated to the new 3-argument signature ---
    std::cout << "Connecting to FlexQL server at 127.0.0.1:8080...\n";
    if (flexql_open("127.0.0.1", 8080, &db) != FLEXQL_OK) {
        std::cerr << "Failed to connect. Is the server running?\n";
        return 1;
    }

    std::cout << "Connected! Welcome to the FlexQL REPL.\n";
    std::cout << "Type your SQL queries. Type 'exit' or 'quit' to close.\n";
    std::cout << "--------------------------------------------------\n";

    std::string input;
    while (true) {
        std::cout << "flexql> ";
        if (!std::getline(std::cin, input)) break;
        
        if (input == "exit" || input == "quit") break;
        if (input.empty()) continue;

        char* errMsg = nullptr;
        
        // --- FIX 2: Updated to the 5-argument callback signature ---
        int rc = flexql_exec(db, input.c_str(), repl_callback, nullptr, &errMsg);
        
        if (rc != FLEXQL_OK) {
            if (errMsg) {
                std::cout << "Error: " << errMsg << "\n";
                flexql_free(errMsg);
            } else {
                std::cout << "Error: Unknown execution error.\n";
            }
        }
    }

    flexql_close(db);
    return 0;
}