#include "../include/flexql.h"
#include "../network/protocol.h" // Re-use your existing networking logic!
#include <string>
#include <vector>
#include <sstream>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <cstring>
#include <cstdlib>

struct FlexQL {
    int socket_fd;
};

extern "C" {

int flexql_open(const char *host, int port, FlexQL **db) {
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) return FLEXQL_ERROR;

    sockaddr_in serv_addr{};
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port = htons(port);
    inet_pton(AF_INET, host, &serv_addr.sin_addr);

    if (connect(sock, (struct sockaddr *)&serv_addr, sizeof(serv_addr)) < 0) {
        close(sock);
        return FLEXQL_ERROR;
    }

    *db = new FlexQL{sock};
    return FLEXQL_OK;
}

void flexql_close(FlexQL *db) {
    if (db) {
        close(db->socket_fd);
        delete db;
    }
}

void flexql_free(void *ptr) {
    if (ptr) free(ptr);
}

int flexql_exec(FlexQL *db, const char *sql, FlexQL_Callback cb, void *data, char **errMsg) {
    if (!db) return FLEXQL_ERROR;

    if (!send_message(db->socket_fd, sql)) return FLEXQL_ERROR;

    std::string response;
    if (!read_message(db->socket_fd, response)) return FLEXQL_ERROR;

    // Handle standard errors
    if (response.find("ERROR:") != std::string::npos) {
        if (errMsg) *errMsg = strdup(response.c_str());
        return FLEXQL_ERROR;
    }

    // If it's a SELECT query and they provided a callback, parse the ASCII table
    if (cb && response.find("rows returned") != std::string::npos) {
        std::istringstream iss(response);
        std::string line;
        
        // 1. Parse Headers
        std::getline(iss, line);
        std::vector<std::string> headers;
        std::istringstream hss(line);
        std::string token;
        while (std::getline(hss, token, '|')) {
            size_t first = token.find_first_not_of(" \t");
            if (first == std::string::npos) continue;
            size_t last = token.find_last_not_of(" \t");
            headers.push_back(token.substr(first, (last - first + 1)));
        }

        // 2. Skip separator line (----------)
        std::getline(iss, line);

        // 3. Prepare column names for the callback
        std::vector<char*> colNames;
        for (auto& h : headers) colNames.push_back(const_cast<char*>(h.c_str()));

        // 4. Parse Data Rows
        while (std::getline(iss, line)) {
            if (line.empty() || line.find("rows returned") != std::string::npos) break;

            std::vector<std::string> rowData;
            std::istringstream rss(line);
            std::string val;
            while (std::getline(rss, val, '|')) {
                size_t first = val.find_first_not_of(" \t");
                if (first != std::string::npos) {
                    size_t last = val.find_last_not_of(" \t");
                    rowData.push_back(val.substr(first, (last - first + 1)));
                } else if (rowData.size() < headers.size()) {
                    rowData.push_back(""); // Empty column fallback
                }
            }
            
            if (rowData.empty()) continue;

            std::vector<char*> argv;
            for (auto& v : rowData) argv.push_back(const_cast<char*>(v.c_str()));

            // Fire the callback!
            if (cb(data, argv.size(), argv.data(), colNames.data()) != 0) {
                break; 
            }
        }
    }

    return FLEXQL_OK;
}

} // extern "C"