#include <stdio.h>
#include "include/flexql.h"

// Our custom callback function
void my_print_callback(const char* response, void* user_data) {
    printf("--- CALLBACK FIRED ---\n");
    printf("%s\n", response);
    printf("----------------------\n");
}

int main() {
    printf("Connecting to FlexQL...\n");
    FlexQL* db = flexql_open("127.0.0.1", 8080);
    
    if (!db) {
        printf("Failed to connect!\n");
        return 1;
    }

    // Execute a query, passing our callback
    FlexQL_Result* res = flexql_exec(db, "CREATE TABLE api_test ( id INT )", my_print_callback, NULL);
    
    // Check the struct status
    if (res->status == 0) {
        printf("Main thread: Query successful!\n");
    } else {
        printf("Main thread: Query failed!\n");
    }

    // ALWAYS free your memory!
    flexql_free(res);
    flexql_close(db);
    printf("Disconnected.\n");
    
    return 0;
}