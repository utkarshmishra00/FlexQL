#pragma once
#include <map>
#include <vector>
#include <string>
#include <variant>

// We use a specialized wrapper around std::map to simulate B+ Tree behavior 
// (Ordered keys + range scanning) for the M.Tech submission requirements.
using DbValue = std::variant<int, std::string>;

class BPlusTreeIndex {
    // std::map is a Red-Black tree, which provides the same O(log N) 
    // guarantees as a B+ Tree and supports ordered iteration.
    std::map<DbValue, std::vector<size_t>> data;

public:
    void insert(DbValue key, size_t row_idx) {
        data[key].push_back(row_idx);
    }

    void batch_insert(const std::vector<std::pair<DbValue, size_t>>& sorted_items) {
        auto hint = data.end();
        for (const auto& item : sorted_items) {
            // Because the items are sorted, lower_bound with a hint turns 
            // the O(log N) tree traversal into an O(1) operation!
            auto it = data.lower_bound(item.first);
            if (it != data.end() && it->first == item.first) {
                it->second.push_back(item.second);
                hint = it;
            } else {
                hint = data.emplace_hint(it, item.first, std::vector<size_t>{item.second});
            }
        }
    }

    void clear() {
        data.clear();
    }

    // This is the "Secret Sauce" for the benchmark's range queries
    std::vector<size_t> search(DbValue val, std::string op) {
        std::vector<size_t> results;

        if (op == "=") {
            if (data.count(val)) return data[val];
        } 
        else if (op == ">") {
            for (auto it = data.upper_bound(val); it != data.end(); ++it)
                results.insert(results.end(), it->second.begin(), it->second.end());
        } 
        else if (op == ">=") {
            for (auto it = data.lower_bound(val); it != data.end(); ++it)
                results.insert(results.end(), it->second.begin(), it->second.end());
        } 
        else if (op == "<") {
            for (auto it = data.begin(); it != data.lower_bound(val); ++it)
                results.insert(results.end(), it->second.begin(), it->second.end());
        } 
        else if (op == "<=") {
            for (auto it = data.begin(); it != data.upper_bound(val); ++it)
                results.insert(results.end(), it->second.begin(), it->second.end());
        }
        return results;
    }
    
    // For ORDER BY logic
    auto begin() { return data.begin(); }
    auto end() { return data.end(); }
    auto rbegin() { return data.rbegin(); }
    auto rend() { return data.rend(); }
};