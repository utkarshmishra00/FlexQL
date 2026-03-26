#pragma once
#include <string>
#include <vector>
#include <cctype>
#include <stdexcept>
#include "ast.h"

enum class TokenType { KEYWORD, IDENTIFIER, SYMBOL, OPERATOR, STRING_LITERAL, NUMBER, EOF_TOKEN };

struct Token {
    TokenType type;
    std::string value;
};

class Lexer {
    std::string input;
    size_t pos = 0;

    void skip_whitespace() {
        // --- THE ULTIMATE FIX ---
        // Any ASCII value 32 or below is a control character (Space, Tab, \n, \r, \0, etc.)
        // By doing this, we instantly strip ALL socket garbage before it even hits the loop!
        while (pos < input.length() && (unsigned char)input[pos] <= 32) {
            pos++;
        }
    }

    bool is_keyword(const std::string& str) {
        return str == "CREATE" || str == "TABLE" || str == "INT" || str == "VARCHAR" || 
               str == "INSERT" || str == "INTO" || str == "VALUES" || 
               str == "SELECT" || str == "FROM" || str == "WHERE" ||
               str == "JOIN" || str == "ON" || str == "TTL" || str == "EXPECTS" ||
               str == "ORDER" || str == "BY" || str == "DESC" || str == "ASC" ||
               str == "INNER" || str == "DELETE" || str == "IF" || str == "NOT" ||
               str == "EXISTS" || str == "DECIMAL"; 
    }

public:
    Lexer(std::string in) : input(std::move(in)) {}

    std::vector<Token> tokenize() {
        std::vector<Token> tokens;
        while (pos < input.length()) {
            skip_whitespace();
            if (pos >= input.length()) break;

            char current = input[pos];

            // Handle Operators (=, >, <, >=, <=)
            if (current == '=' || current == '>' || current == '<') {
                std::string op(1, current);
                if (pos + 1 < input.length() && input[pos+1] == '=') {
                    op += input[++pos]; // Catch >= and <=
                }
                tokens.push_back({TokenType::OPERATOR, op});
                pos++;
                continue;
            }

            // Handle Symbols (including ';' for skipping trailing colons)
            if (current == '(' || current == ')' || current == ',' || current == '*' || current == ';') {
                tokens.push_back({TokenType::SYMBOL, std::string(1, current)});
                pos++;
                continue;
            }

            // Handle String Literals
            if (current == '\'') {
                pos++;
                std::string val;
                while (pos < input.length() && input[pos] != '\'') val += input[pos++];
                if (pos < input.length()) pos++; 
                tokens.push_back({TokenType::STRING_LITERAL, val});
                continue;
            }

            // Handle Numbers (and negative signs/decimals)
            if (std::isdigit(current) || current == '-') {
                std::string num;
                if (current == '-') num += input[pos++];
                while (pos < input.length() && (std::isdigit(input[pos]) || input[pos] == '.')) num += input[pos++];
                tokens.push_back({TokenType::NUMBER, num});
                continue;
            }

            // Handle Identifiers and Keywords (Allowing '.' for Table.Column notation)
            if (std::isalpha(current) || current == '_') {
                std::string word;
                while (pos < input.length() && (std::isalnum(input[pos]) || input[pos] == '_' || input[pos] == '.')) {
                    word += std::toupper(input[pos]);
                    pos++;
                }
                if (is_keyword(word)) tokens.push_back({TokenType::KEYWORD, word});
                else tokens.push_back({TokenType::IDENTIFIER, word});
                continue;
            }

            // --- THE DEBUG LOGGER ---
            // If it crashes now, it will tell us the EXACT ASCII integer of the rogue byte.
            throw std::runtime_error("Lexer error: Unexpected char ASCII [" + std::to_string((int)current) + "]");
        }
        tokens.push_back({TokenType::EOF_TOKEN, ""});
        return tokens;
    }
};

class Parser {
    std::vector<Token> tokens;
    size_t pos = 0;

    Token peek() { return (pos < tokens.size()) ? tokens[pos] : tokens.back(); }
    Token advance() { return (pos < tokens.size()) ? tokens[pos++] : tokens.back(); }

    void expect(TokenType type, const std::string& value = "") {
        Token t = advance();
        if (t.type != type || (!value.empty() && t.value != value)) {
            throw std::runtime_error("Parser expected '" + value + "', got '" + t.value + "'");
        }
    }

public:
    Parser(std::vector<Token> t) : tokens(std::move(t)) {}

    AST parse() {
        AST ast;
        Token t = peek();

        if (t.type == TokenType::KEYWORD && t.value == "CREATE") {
            ast.type = AST::StatementType::CREATE_TABLE;
            expect(TokenType::KEYWORD, "CREATE"); expect(TokenType::KEYWORD, "TABLE");
            
            // --- NEW: Handle IF NOT EXISTS ---
            if (peek().value == "IF") {
                advance(); expect(TokenType::KEYWORD, "NOT"); expect(TokenType::KEYWORD, "EXISTS");
            }
            
            ast.create_table.table_name = advance().value;
            expect(TokenType::SYMBOL, "(");
            
            while (peek().value != ")") {
                Token colName = advance(); 
                Token colType = advance();
                
                // --- NEW: Map DECIMAL to INT and handle VARCHAR(64) ---
                DataType dt = DataType::VARCHAR;
                if (colType.value == "INT" || colType.value == "DECIMAL") dt = DataType::INT;
                
                if (colType.value == "VARCHAR") {
                    if (peek().value == "(") {
                        advance(); advance(); advance(); // Skip ( 64 )
                    }
                }
                
                ast.create_table.columns.push_back({colName.value, dt});
                if (peek().value == ",") advance(); 
            }
            expect(TokenType::SYMBOL, ")");
            
            if (peek().type != TokenType::EOF_TOKEN && peek().value == "EXPECTS") {
                expect(TokenType::KEYWORD, "EXPECTS");
                Token num_tok = advance();
                ast.create_table.expected_rows = std::stoull(num_tok.value);
            }
        } 
        else if (t.type == TokenType::KEYWORD && t.value == "DELETE") {
            // --- NEW: Handle DELETE FROM ---
            ast.type = AST::StatementType::DELETE;
            expect(TokenType::KEYWORD, "DELETE"); expect(TokenType::KEYWORD, "FROM");
            ast.delete_stmt.table_name = advance().value;
        }
        else if (t.type == TokenType::KEYWORD && t.value == "INSERT") {
            ast.type = AST::StatementType::INSERT;
            expect(TokenType::KEYWORD, "INSERT"); expect(TokenType::KEYWORD, "INTO");
            ast.insert.table_name = advance().value;
            expect(TokenType::KEYWORD, "VALUES"); 

            while (true) {
                expect(TokenType::SYMBOL, "(");
                std::vector<std::string> current_row;
                while (peek().value != ")") {
                    current_row.push_back(advance().value);
                    if (peek().value == ",") advance();
                }
                expect(TokenType::SYMBOL, ")");
                ast.insert.values_list.push_back(current_row);

                if (peek().type == TokenType::SYMBOL && peek().value == ",") advance(); 
                else break; 
            }

            if (peek().type != TokenType::EOF_TOKEN && peek().value == "TTL") {
                expect(TokenType::KEYWORD, "TTL");
                ast.insert.ttl_seconds = std::stoi(advance().value);
            }
        }
        else if (t.type == TokenType::KEYWORD && t.value == "SELECT") {
            ast.type = AST::StatementType::SELECT;
            expect(TokenType::KEYWORD, "SELECT");

            if (peek().value == "*") {
                ast.select.columns.push_back("*");
                advance();
            } else {
                while (peek().value != "FROM") {
                    ast.select.columns.push_back(advance().value);
                    if (peek().value == ",") advance();
                }
            }

            expect(TokenType::KEYWORD, "FROM");
            ast.select.table_name = advance().value;

            // --- NEW: Handle INNER JOIN ---
            if (peek().value == "INNER") advance(); // Skip optional INNER
            if (peek().type != TokenType::EOF_TOKEN && peek().value == "JOIN") {
                expect(TokenType::KEYWORD, "JOIN");
                ast.select.join.active = true;
                ast.select.join.table_name = advance().value;
                
                expect(TokenType::KEYWORD, "ON");
                ast.select.join.left_col = advance().value;
                expect(TokenType::OPERATOR, "=");
                ast.select.join.right_col = advance().value;
            }

            if (peek().type != TokenType::EOF_TOKEN && peek().value == "WHERE") {
                expect(TokenType::KEYWORD, "WHERE");
                ast.select.where.active = true;
                ast.select.where.column = advance().value;
                ast.select.where.op = advance().value; // Captures >, <, >=, <=, =
                ast.select.where.value = advance().value;
            }
            
            // --- NEW: Handle ORDER BY ---
            if (peek().type != TokenType::EOF_TOKEN && peek().value == "ORDER") {
                expect(TokenType::KEYWORD, "ORDER");
                expect(TokenType::KEYWORD, "BY");
                ast.select.order_by.active = true;
                ast.select.order_by.column = advance().value;
                
                if (peek().value == "DESC") {
                    ast.select.order_by.descending = true;
                    advance();
                } else if (peek().value == "ASC") {
                    advance();
                }
            }
        }
        else {
            throw std::runtime_error("Unsupported SQL statement.");
        }
        
        // Skip trailing semicolon if present
        if (peek().value == ";") advance();

        return ast;
    }
};