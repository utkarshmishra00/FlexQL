#include <iostream>
#include <chrono>
#include <string>
#include <vector>
#include "../include/flexql.h" // Ensure this path matches your project structure

// A simple callback to print the result row to the console
int print_row_callback(void *data, int argc, char **argv, char **azColName) {
    for(int i = 0; i < argc; i++) {
        std::cout << azColName[i] << "\t| " << (argv[i] ? argv[i] : "NULL") << "\t| ";
    }
    std::cout << "\n";
    return 0;
}

int main() {
    FlexQL *db = nullptr;
    
    // Connect to the server
    if (flexql_open("127.0.0.1", 8080, &db) != FLEXQL_OK) {
        std::cerr << "Failed to connect to FlexQL server on port 8080.\n";
        return 1;
    }

    std::cout << "=====================================\n";
    std::cout << "      FlexQL Performance Suite       \n";
    std::cout << "=====================================\n";

    // 1. Setup Table
    std::cout << "[1/4] Creating test table...\n";
    flexql_exec(db, "CREATE TABLE perf ( id INT, val VARCHAR ) EXPECTS 100000", nullptr, nullptr, nullptr);

    // 2. Insert 100,000 Rows in BULK
    const int NUM_ROWS = 100000;
    const int BATCH_SIZE = 1000;
    std::cout << "[2/4] Inserting " << NUM_ROWS << " rows via BULK INSERTS. Please wait...\n";
    
    auto start_insert = std::chrono::high_resolution_clock::now();
    for (int i = 0; i < NUM_ROWS; i += BATCH_SIZE) {
        std::string query = "INSERT INTO perf VALUES ";
        for (int j = 0; j < BATCH_SIZE; j++) {
            int curr = i + j;
            query += "( " + std::to_string(curr) + ", 'Data_" + std::to_string(curr) + "' )";
            if (j < BATCH_SIZE - 1) query += ", ";
        }
        char* errMsg = nullptr;
        flexql_exec(db, query.c_str(), nullptr, nullptr, &errMsg);
        if (errMsg) flexql_free(errMsg);
    }
    auto end_insert = std::chrono::high_resolution_clock::now();
    auto insert_ms = std::chrono::duration_cast<std::chrono::milliseconds>(end_insert - start_insert).count();
    std::cout << "      -> Insertions completed in " << insert_ms << " ms.\n";

    // 3. Test Indexed Lookup (Now using B+ Tree!)
    std::cout << "[3/4] Testing Indexed Lookup (Primary Key)...\n";
    auto start_idx = std::chrono::high_resolution_clock::now();
    
    std::cout << "Result preview:\n-----------------------------------\n";
    flexql_exec(db, "SELECT * FROM perf WHERE id = 5000", print_row_callback, nullptr, nullptr);
    
    auto end_idx = std::chrono::high_resolution_clock::now();
    auto idx_us = std::chrono::duration_cast<std::chrono::microseconds>(end_idx - start_idx).count();
    std::cout << "[INDEX SCAN] End-to-end network latency: " << idx_us << " us\n";

    // 4. Test Full Table Scan
    std::cout << "[4/4] Testing Full Table Scan (Non-indexed column)...\n";
    auto start_scan = std::chrono::high_resolution_clock::now();
    
    std::cout << "Result preview:\n-----------------------------------\n";
    flexql_exec(db, "SELECT * FROM perf WHERE val = 'Data_9999'", print_row_callback, nullptr, nullptr);
    
    auto end_scan = std::chrono::high_resolution_clock::now();
    auto scan_us = std::chrono::duration_cast<std::chrono::microseconds>(end_scan - start_scan).count();
    std::cout << "[FULL TABLE SCAN] End-to-end network latency: " << scan_us << " us\n";

    std::cout << "=====================================\n";
    
    flexql_close(db);
    return 0;
}