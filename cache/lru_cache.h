#pragma once
#include <string>
#include <unordered_map>
#include <list>
#include <mutex> // NEW: For thread safety

class LRUCache {
    size_t capacity;
    std::list<std::pair<std::string, std::string>> items; 
    std::unordered_map<std::string, std::list<std::pair<std::string, std::string>>::iterator> map;
    
    std::mutex mtx; // NEW: Protects the cache from race conditions

public:
    LRUCache(size_t cap) : capacity(cap) {}

    bool get(const std::string& key, std::string& out_val) {
        std::lock_guard<std::mutex> lock(mtx); // Locks until the function returns
        
        auto it = map.find(key);
        if (it == map.end()) return false; 
        
        items.splice(items.begin(), items, it->second);
        out_val = it->second->second;
        return true;
    }

    void put(const std::string& key, const std::string& val) {
        std::lock_guard<std::mutex> lock(mtx); // Locks until the function returns
        
        auto it = map.find(key);
        if (it != map.end()) {
            items.splice(items.begin(), items, it->second);
            it->second->second = val;
            return;
        }

        if (items.size() >= capacity) {
            auto last = items.back();
            map.erase(last.first);
            items.pop_back();
        }

        items.push_front({key, val});
        map[key] = items.begin();
    }

    void clear() {
        std::lock_guard<std::mutex> lock(mtx); // Locks until the function returns
        items.clear();
        map.clear();
    }
};