================================================================================
FLEXQL: A flexible SQL like database driver
================================================================================
Author: Utkarsh Mishra (Roll No: 25CS60R27)
Affiliation: CSE, Indian Institute of Technology Kharagpur
Repository: https://github.com/utkarshmishra00/FlexQL
--------------------------------------------------------------------------------

1. SYSTEM OVERVIEW
FlexQL is a specialized In-Memory Database Management System (IMDBMS) developed 
for high-throughput analytical queries. It utilizes a Decomposed Storage 
Model (DSM) and a B+ Tree indexing layer to optimize memory bandwidth and 
query execution speed.

Key Features:
- Storage: Columnar (DSM) via std::vector for L1/L2 cache efficiency.
- Indexing: Custom B+ Tree supporting O(log N) lookups and range scans.
- Concurrency: Shared-Exclusive (MRSW) locking via std::shared_mutex.
- Caching: Strictly consistent LRU result-set caching.
- TTL: Asynchronous "Mark-and-Compact" Reaper thread for memory reclamation.

2. PREREQUISITES
The system is developed for Linux environments. Ensure the following are installed:
- G++ (C++17 support)
- CMake (3.10+)
- Make
- Pthreads library

To install on Fedora:
$ sudo dnf install gcc-c++ cmake make gdb valgrind

Installation on Ubuntu/Debian:
$ sudo apt update
$ sudo apt install build-essential cmake gdb valgrind

3. COMPILATION AND BUILD
FlexQL uses CMake to generate platform-specific Makefiles.

$ mkdir -p build && cd build
$ cmake ..
$ make -j$(nproc)

4. EXECUTION INSTRUCTIONS
FlexQL operates on a Client-Server model over TCP/IP (Default Port: 8080).

Step 1: Start the Server (Terminal 1)
$ ./flexqld

Step 2: Run Benchmarks or CLI (Terminal 2)
- To run the 1,000,000 row stress test:
  $ ./benchmark_flexql

- To enter the interactive SQL shell:
  $ ./flexql-cli

- To run the 100k row regression suite:
  $ ./perf_test

5. PERFORMANCE METRICS
Based on the 1,000,000-row benchmark:
- Throughput: ~46,500+ rows/sec
- Latency (1M rows): ~21.4 seconds
- Unit Test Pass Rate: 22/22 (100%)

6. PROJECT STRUCTURE
- /cache       : LRU Cache implementation.
- /client      : C-API and REPL shell logic.
- /concurrency : Thread-pool management.
- /include     : External API headers (flexql.h).
- /index       : B+ Tree data structures.
- /network     : TCP Protocol definitions.
- /parser      : Manual Lexer and Recursive Descent Parser.
- /server      : TCP Server and client handling.
- /storage     : Columnar engine and Relational Algebra logic.
- /tests       : Benchmarking and Unit Test suites.

================================================================================
Developed for Design LAB, IIT Kharagpur (March 2026)
================================================================================
