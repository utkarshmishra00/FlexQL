#pragma once
#include <string>
#include <vector>

enum class DataType { INT, VARCHAR, UNKNOWN };

struct ColumnDef {
    std::string name;
    DataType type;
};

struct CreateTableStatement {
    std::string table_name;
    std::vector<ColumnDef> columns;
    size_t expected_rows = 0;
};

struct InsertStatement {
    std::string table_name;
    std::vector<std::vector<std::string>> values_list;
    int ttl_seconds = 0; 
};

struct WhereClause {
    bool active = false; 
    std::string column;
    std::string op;      
    std::string value;
};

struct JoinClause {
    bool active = false;
    std::string table_name;
    std::string left_col;
    std::string right_col;
};

// --- NEW: ORDER BY Clause ---
struct OrderByClause {
    bool active = false;
    std::string column;
    bool descending = false;
};

struct SelectStatement {
    std::string table_name;
    std::vector<std::string> columns; 
    JoinClause join; 
    WhereClause where;
    OrderByClause order_by; // NEW
};

// --- NEW: DELETE Statement ---
struct DeleteStatement {
    std::string table_name;
};

struct AST {
    enum class StatementType { CREATE_TABLE, INSERT, SELECT, DELETE, UNKNOWN } type = StatementType::UNKNOWN;
    CreateTableStatement create_table;
    InsertStatement insert;
    SelectStatement select; 
    DeleteStatement delete_stmt; // NEW
};