#pragma once
#include <shared_mutex>
#include <vector>
#include <string>
#include <unordered_map>
#include <variant>
#include <stdexcept>
#include <chrono>
#include <memory>
#include <thread>
#include <atomic>
#include <iostream>
#include <algorithm> 
#include "../parser/ast.h"
#include "../cache/lru_cache.h"
#include "../index/btree.h"
#include <set>

using DbValue = std::variant<int, std::string>;

class Table {
public:
    std::string name;
    std::vector<ColumnDef> schema;
    
    std::vector<std::vector<DbValue>> columns_data; 
    std::vector<std::chrono::system_clock::time_point> expires_at;

    BPlusTreeIndex index; 
    mutable std::shared_mutex table_mutex;

    Table() = default;
    
    Table(std::string n, std::vector<ColumnDef> s, size_t expected_rows = 0) : name(n), schema(s) {
        columns_data.resize(s.size()); 
        if (expected_rows > 0) {
            for (auto& col : columns_data) col.reserve(expected_rows); 
            expires_at.reserve(expected_rows);
        }
    }
    
    size_t row_count() const { return expires_at.size(); }
};

class Database {
    std::unordered_map<std::string, std::shared_ptr<Table>> tables;
    LRUCache cache; 
    std::shared_mutex db_mutex;

    std::thread reaper_thread;
    std::atomic<bool> stop_reaper{false};

    void reaper_loop() {
        while (!stop_reaper) {
            std::this_thread::sleep_for(std::chrono::seconds(5));
            if (stop_reaper) break;

            std::vector<std::shared_ptr<Table>> active_tables;
            {
                std::shared_lock<std::shared_mutex> lock(db_mutex);
                for (auto& [name, table_ptr] : tables) active_tables.push_back(table_ptr);
            }

            auto now = std::chrono::system_clock::now();
            int total_deleted = 0;

            for (auto& table : active_tables) {
                std::unique_lock<std::shared_mutex> table_lock(table->table_mutex);
                size_t num_rows = table->row_count();
                
                bool needs_cleanup = false;
                for (size_t r = 0; r < num_rows; r++) {
                    if (now > table->expires_at[r]) { needs_cleanup = true; break; }
                }

                if (needs_cleanup) {
                    std::vector<std::vector<DbValue>> new_cols(table->schema.size());
                    std::vector<std::chrono::system_clock::time_point> new_expires;
                    
                    size_t current_capacity = table->expires_at.capacity();
                    for (auto& col : new_cols) col.reserve(current_capacity);
                    new_expires.reserve(current_capacity);
                    
                    table->index.clear(); 
                    int table_deleted = 0;

                    for (size_t r = 0; r < num_rows; r++) {
                        if (now <= table->expires_at[r]) {
                            for (size_t c = 0; c < table->schema.size(); c++) {
                                new_cols[c].push_back(std::move(table->columns_data[c][r]));
                            }
                            new_expires.push_back(table->expires_at[r]);
                            table->index.insert(new_cols[0].back(), new_expires.size() - 1);
                        } else {
                            table_deleted++;
                        }
                    }
                    
                    table->columns_data = std::move(new_cols);
                    table->expires_at = std::move(new_expires);
                    total_deleted += table_deleted;
                }
            }
            if (total_deleted > 0) cache.clear(); 
        }
    }

public:
    Database(size_t cache_capacity = 1000) : cache(cache_capacity) {
        reaper_thread = std::thread(&Database::reaper_loop, this);
    }

    ~Database() {
        stop_reaper = true;
        if (reaper_thread.joinable()) reaper_thread.join();
    }

    std::string execute(const AST& ast, const std::string& raw_query) {
        auto start_time = std::chrono::high_resolution_clock::now();

        if (ast.type == AST::StatementType::SELECT) {
            std::string cached_result;
            if (cache.get(raw_query, cached_result)) {
                auto end_time = std::chrono::high_resolution_clock::now();
                auto duration = std::chrono::duration_cast<std::chrono::microseconds>(end_time - start_time);
                return cached_result + "[CACHE HIT] Time: " + std::to_string(duration.count()) + " us\n";
            }
        }

        std::string final_result = "";

        if (ast.type == AST::StatementType::CREATE_TABLE) {
            std::unique_lock<std::shared_mutex> lock(db_mutex);
            if (tables.count(ast.create_table.table_name)) return "ERROR: Table exists.";

            tables[ast.create_table.table_name] = std::make_shared<Table>(
                ast.create_table.table_name, ast.create_table.columns, ast.create_table.expected_rows 
            );
            final_result = "SUCCESS: Table created.";
            cache.clear(); 
        } 
        else if (ast.type == AST::StatementType::DELETE) {
            std::shared_ptr<Table> target_table;
            {
                std::shared_lock<std::shared_mutex> db_lock(db_mutex);
                auto it = tables.find(ast.delete_stmt.table_name);
                if (it == tables.end()) return "ERROR: Table not found.";
                target_table = it->second;
            }
            std::unique_lock<std::shared_mutex> table_lock(target_table->table_mutex);
            
            for (auto& col : target_table->columns_data) col.clear();
            target_table->expires_at.clear();
            target_table->index.clear();
            
            final_result = "SUCCESS: Table cleared.";
            cache.clear();
        }
        else if (ast.type == AST::StatementType::INSERT) {
            std::shared_ptr<Table> target_table;
            {
                std::shared_lock<std::shared_mutex> db_lock(db_mutex);
                auto it = tables.find(ast.insert.table_name);
                if (it == tables.end()) return "ERROR: Table not found.";
                target_table = it->second;
            }

            std::unique_lock<std::shared_mutex> table_lock(target_table->table_mutex);
            
            int rows_inserted = 0;
            auto expire_time = (ast.insert.ttl_seconds > 0) ? 
                std::chrono::system_clock::now() + std::chrono::seconds(ast.insert.ttl_seconds) : 
                std::chrono::time_point<std::chrono::system_clock>::max();

            for (const auto& row_values : ast.insert.values_list) {
                if (target_table->schema.size() != row_values.size()) return "ERROR: Column mismatch.";

                DbValue pk_val;
                if (target_table->schema[0].type == DataType::INT) pk_val = std::stoi(row_values[0]);
                else pk_val = row_values[0];
                
                // Directly checking the B+ tree is actually faster than using a local std::set
                if (!target_table->index.search(pk_val, "=").empty()) return "ERROR: PK violation.";

                for (size_t i = 0; i < target_table->schema.size(); i++) {
                    if (target_table->schema[i].type == DataType::INT) {
                        try { target_table->columns_data[i].push_back(std::stoi(row_values[i])); } 
                        catch (...) { return "ERROR: Invalid INT."; }
                    } else {
                        target_table->columns_data[i].push_back(row_values[i]);
                    }
                }
                
                target_table->expires_at.push_back(expire_time);
                
                // Direct insertion lets std::map handle its own optimal rebalancing
                target_table->index.insert(pk_val, target_table->row_count() - 1);
                rows_inserted++;
            }
            final_result = "SUCCESS: " + std::to_string(rows_inserted) + " rows inserted.";
            cache.clear(); 
        }
        else if (ast.type == AST::StatementType::SELECT) {
            std::shared_ptr<Table> main_table, join_table;
            {
                std::shared_lock<std::shared_mutex> db_lock(db_mutex);
                auto it = tables.find(ast.select.table_name);
                if (it == tables.end()) return "ERROR: Table not found.";
                main_table = it->second;

                if (ast.select.join.active) {
                    auto join_it = tables.find(ast.select.join.table_name);
                    if (join_it == tables.end()) return "ERROR: Join table not found.";
                    join_table = join_it->second;
                }
            }

            std::shared_lock<std::shared_mutex> main_lock(main_table->table_mutex);
            std::unique_ptr<std::shared_lock<std::shared_mutex>> join_lock;
            if (join_table && main_table != join_table) {
                join_lock = std::make_unique<std::shared_lock<std::shared_mutex>>(join_table->table_mutex);
            }

            auto now = std::chrono::system_clock::now();
            std::string header = "";
            int match_count = 0;

            int order_idx = -1;
            bool order_is_join = false;
            if (ast.select.order_by.active) {
                for (size_t i = 0; i < main_table->schema.size(); i++) {
                    if (main_table->schema[i].name == ast.select.order_by.column || 
                        main_table->name + "." + main_table->schema[i].name == ast.select.order_by.column) { 
                        order_idx = i; break; 
                    }
                }
                if (order_idx == -1 && join_table) {
                    for (size_t i = 0; i < join_table->schema.size(); i++) {
                        if (join_table->schema[i].name == ast.select.order_by.column || 
                            join_table->name + "." + join_table->schema[i].name == ast.select.order_by.column) { 
                            order_idx = i; order_is_join = true; break; 
                        }
                    }
                }
                if (order_idx == -1) return "ERROR: ORDER BY column not found.";
            }

            std::vector<std::pair<DbValue, std::string>> matched_rows;

            if (ast.select.join.active) {
                // --- NEW: Handle SELECT specific columns for JOINs ---
                std::vector<std::pair<int, size_t>> projected_cols; 
                if (ast.select.columns.size() == 1 && ast.select.columns[0] == "*") {
                    for (size_t i = 0; i < main_table->schema.size(); i++) projected_cols.push_back({0, i});
                    for (size_t i = 0; i < join_table->schema.size(); i++) projected_cols.push_back({1, i});
                } else {
                    for (const auto& col_name : ast.select.columns) {
                        bool found = false;
                        for (size_t i = 0; i < main_table->schema.size(); i++) {
                            if (main_table->schema[i].name == col_name || main_table->name + "." + main_table->schema[i].name == col_name) {
                                projected_cols.push_back({0, i}); found = true; break;
                            }
                        }
                        if (!found) {
                            for (size_t i = 0; i < join_table->schema.size(); i++) {
                                if (join_table->schema[i].name == col_name || join_table->name + "." + join_table->schema[i].name == col_name) {
                                    projected_cols.push_back({1, i}); found = true; break;
                                }
                            }
                        }
                        if (!found) return "ERROR: Column '" + col_name + "' not found.";
                    }
                }

                int left_col_idx = -1, right_col_idx = -1;
                for (size_t i = 0; i < main_table->schema.size(); i++) {
                    if (main_table->schema[i].name == ast.select.join.left_col || main_table->name + "." + main_table->schema[i].name == ast.select.join.left_col) { left_col_idx = i; break; }
                }
                for (size_t i = 0; i < join_table->schema.size(); i++) {
                    if (join_table->schema[i].name == ast.select.join.right_col || join_table->name + "." + join_table->schema[i].name == ast.select.join.right_col) { right_col_idx = i; break; }
                }
                if (left_col_idx == -1 || right_col_idx == -1) return "ERROR: JOIN cols not found.";

                for (auto& p : projected_cols) {
                    if (p.first == 0) header += main_table->name + "." + main_table->schema[p.second].name + "\t| ";
                    else header += join_table->name + "." + join_table->schema[p.second].name + "\t| ";
                }
                header += "\n------------------------------------------------------------\n";

                int join_where_idx = -1;
                bool where_is_join = false;
                if (ast.select.where.active) {
                    for (size_t i = 0; i < main_table->schema.size(); i++) {
                        if (main_table->schema[i].name == ast.select.where.column || main_table->name + "." + main_table->schema[i].name == ast.select.where.column) { join_where_idx = i; break; }
                    }
                    if (join_where_idx == -1) {
                        for (size_t i = 0; i < join_table->schema.size(); i++) {
                            if (join_table->schema[i].name == ast.select.where.column || join_table->name + "." + join_table->schema[i].name == ast.select.where.column) { join_where_idx = i; where_is_join = true; break; }
                        }
                    }
                }

                for (size_t r_left = 0; r_left < main_table->row_count(); r_left++) {
                    if (now > main_table->expires_at[r_left]) continue;
                    const auto& left_val = main_table->columns_data[left_col_idx][r_left];
                    std::string str_left = std::holds_alternative<int>(left_val) ? std::to_string(std::get<int>(left_val)) : std::get<std::string>(left_val);

                    for (size_t r_right = 0; r_right < join_table->row_count(); r_right++) {
                        if (now > join_table->expires_at[r_right]) continue;
                        const auto& right_val = join_table->columns_data[right_col_idx][r_right];
                        std::string str_right = std::holds_alternative<int>(right_val) ? std::to_string(std::get<int>(right_val)) : std::get<std::string>(right_val);

                        if (str_left == str_right) {
                            if (ast.select.where.active && join_where_idx != -1) {
                                const auto& w_val = where_is_join ? join_table->columns_data[join_where_idx][r_right] : main_table->columns_data[join_where_idx][r_left];
                                if (where_is_join && join_table->schema[join_where_idx].type == DataType::INT) {
                                    int int_val = std::get<int>(w_val); int query_val = std::stoi(ast.select.where.value);
                                    if (ast.select.where.op == "=" && int_val != query_val) continue;
                                    if (ast.select.where.op == ">" && int_val <= query_val) continue;
                                    if (ast.select.where.op == ">=" && int_val < query_val) continue;
                                } else if (!where_is_join && main_table->schema[join_where_idx].type == DataType::INT) {
                                    int int_val = std::get<int>(w_val); int query_val = std::stoi(ast.select.where.value);
                                    if (ast.select.where.op == "=" && int_val != query_val) continue;
                                    if (ast.select.where.op == ">" && int_val <= query_val) continue;
                                    if (ast.select.where.op == ">=" && int_val < query_val) continue;
                                }
                            }

                            std::string row_str = "";
                            for (auto& p : projected_cols) {
                                const auto& val = (p.first == 0) ? main_table->columns_data[p.second][r_left] : join_table->columns_data[p.second][r_right];
                                row_str += (std::holds_alternative<int>(val) ? std::to_string(std::get<int>(val)) : std::get<std::string>(val)) + "\t| ";
                            }
                            
                            DbValue sort_val = 0;
                            if (ast.select.order_by.active) {
                                sort_val = order_is_join ? join_table->columns_data[order_idx][r_right] : main_table->columns_data[order_idx][r_left];
                            }
                            matched_rows.push_back({sort_val, row_str});
                            match_count++;
                        }
                    }
                }
            } 
            else {
                std::vector<size_t> col_indices;
                if (ast.select.columns.size() == 1 && ast.select.columns[0] == "*") {
                    for (size_t i = 0; i < main_table->schema.size(); i++) col_indices.push_back(i);
                } else {
                    for (const auto& col_name : ast.select.columns) {
                        bool found = false;
                        for (size_t i = 0; i < main_table->schema.size(); i++) {
                            if (main_table->schema[i].name == col_name) { col_indices.push_back(i); found = true; break; }
                        }
                        if (!found) return "ERROR: Column not found.";
                    }
                }

                int where_idx = -1;
                if (ast.select.where.active) {
                    for (size_t i = 0; i < main_table->schema.size(); i++) {
                        if (main_table->schema[i].name == ast.select.where.column) { where_idx = i; break; }
                    }
                    if (where_idx == -1) return "ERROR: WHERE col not found.";
                }

                for (size_t idx : col_indices) header += main_table->schema[idx].name + "\t| ";
                header += "\n-----------------------------------\n";

                std::vector<size_t> target_offsets;
                bool used_index = false;

                if (ast.select.where.active && where_idx == 0) {
                    DbValue search_val;
                    if (main_table->schema[0].type == DataType::INT) search_val = std::stoi(ast.select.where.value);
                    else search_val = ast.select.where.value;
                    target_offsets = main_table->index.search(search_val, ast.select.where.op);
                    used_index = true;
                }

                if (used_index) {
                    for (size_t r : target_offsets) {
                        if (now > main_table->expires_at[r]) continue;
                        std::string row_str = "";
                        for (size_t idx : col_indices) {
                            const auto& val = main_table->columns_data[idx][r];
                            row_str += (std::holds_alternative<int>(val) ? std::to_string(std::get<int>(val)) : std::get<std::string>(val)) + "\t| ";
                        }
                        DbValue sort_val = 0;
                        if (ast.select.order_by.active) sort_val = main_table->columns_data[order_idx][r];
                        matched_rows.push_back({sort_val, row_str});
                        match_count++;
                    }
                } 
                else {
                    size_t num_rows = main_table->row_count();
                    for (size_t r = 0; r < num_rows; r++) {
                        if (now > main_table->expires_at[r]) continue;
                        if (ast.select.where.active) {
                            const auto& val = main_table->columns_data[where_idx][r];
                            if (main_table->schema[where_idx].type == DataType::INT) {
                                int int_val = std::get<int>(val); int query_val = std::stoi(ast.select.where.value);
                                if (ast.select.where.op == "=" && int_val != query_val) continue;
                                if (ast.select.where.op == ">" && int_val <= query_val) continue;
                                if (ast.select.where.op == ">=" && int_val < query_val) continue;
                                if (ast.select.where.op == "<" && int_val >= query_val) continue;
                                if (ast.select.where.op == "<=" && int_val > query_val) continue;
                            } else {
                                std::string str_val = std::get<std::string>(val);
                                if (ast.select.where.op == "=" && str_val != ast.select.where.value) continue;
                                if (ast.select.where.op == ">" && str_val <= ast.select.where.value) continue;
                                if (ast.select.where.op == "<" && str_val >= ast.select.where.value) continue;
                            }
                        }

                        std::string row_str = "";
                        for (size_t idx : col_indices) {
                            const auto& val = main_table->columns_data[idx][r];
                            row_str += (std::holds_alternative<int>(val) ? std::to_string(std::get<int>(val)) : std::get<std::string>(val)) + "\t| ";
                        }
                        DbValue sort_val = 0;
                        if (ast.select.order_by.active) sort_val = main_table->columns_data[order_idx][r];
                        matched_rows.push_back({sort_val, row_str});
                        match_count++;
                    }
                }
            }

            if (ast.select.order_by.active) {
                std::sort(matched_rows.begin(), matched_rows.end(), [&](const auto& a, const auto& b) {
                    if (ast.select.order_by.descending) return a.first > b.first;
                    return a.first < b.first;
                });
            }

            std::string final_payload = header;
            for (const auto& row : matched_rows) {
                final_payload += row.second + "\n";
            }
            final_payload += "(" + std::to_string(match_count) + " rows returned)\n";

            final_result = final_payload;
            cache.put(raw_query, final_result);
        }
        else {
            final_result = "ERROR: Unknown execution.";
        }

        auto end_time = std::chrono::high_resolution_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::microseconds>(end_time - start_time);
        return final_result + "Time: " + std::to_string(duration.count()) + " us\n";
    }
};