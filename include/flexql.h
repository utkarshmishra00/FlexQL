#pragma once

#define FLEXQL_OK 0
#define FLEXQL_ERROR 1

// Opaque pointer for the database connection
struct FlexQL; 

// The callback signature the benchmark expects
typedef int (*FlexQL_Callback)(void *data, int argc, char **argv, char **azColName);

#ifdef __cplusplus
extern "C" {
#endif

int flexql_open(const char *host, int port, FlexQL **db);
int flexql_exec(FlexQL *db, const char *sql, FlexQL_Callback cb, void *data, char **errMsg);
void flexql_close(FlexQL *db);
void flexql_free(void *ptr);

#ifdef __cplusplus
}
#endif