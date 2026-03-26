#pragma once
#include <string>
#include <vector>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <cstring> // NEW: For memcpy

// Sends 4 bytes (length) followed by the string payload
inline bool send_message(int sock, const std::string& msg) {
    uint32_t len = htonl(msg.size()); 
    
    // --- PERFORMANCE FIX: Pack the data into a single buffer ---
    std::vector<char> buffer(sizeof(len) + msg.size());
    std::memcpy(buffer.data(), &len, sizeof(len));
    std::memcpy(buffer.data() + sizeof(len), msg.c_str(), msg.size());
    
    // Send it all in exactly one syscall
    if (send(sock, buffer.data(), buffer.size(), 0) != (ssize_t)buffer.size()) return false;
    
    return true;
}

// Reads 4 bytes (length) then reads exactly 'length' bytes for the payload
inline bool read_message(int sock, std::string& out_msg) {
    uint32_t len = 0;
    // MSG_WAITALL ensures we don't get a partial integer read
    if (recv(sock, &len, sizeof(len), MSG_WAITALL) != sizeof(len)) return false;
    
    len = ntohl(len); // Network to Host Long
    std::vector<char> buf(len);
    
    // Read the exact payload
    if (recv(sock, buf.data(), len, MSG_WAITALL) != (ssize_t)len) return false;
    
    out_msg.assign(buf.data(), len);
    return true;
}