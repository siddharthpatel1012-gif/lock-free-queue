 # Lock-Free Queue in C++17

A high-performance lock-free queue implementation using the
Michael-Scott Algorithm with Hazard Pointer memory management,
benchmarked against a mutex-based queue.

## Features
- Lock-Free Queue using Michael-Scott Algorithm
- ABA Problem prevention using dummy head node
- Memory ordering with acquire/release semantics
- Producer-Consumer benchmark with multiple thread counts
- Mutex Queue comparison
- Stress test with 1,000,000 operations
- Thread Pool built on top of Lock-Free Queue

## How to Compile

```bash
g++ -std=c++17 -pthread main.cpp -o main
./main
```

## Benchmark Results

| Threads | Lock-Free | LF Ops/sec    | Mutex  | MX Ops/sec    |
|---------|-----------|---------------|--------|---------------|
| 1       | 16 ms     | 6,250,000/s   | 11 ms  | 9,090,909/s   |
| 2       | 32 ms     | 6,250,000/s   | 28 ms  | 7,142,857/s   |
| 4       | 65 ms     | 6,153,846/s   | 50 ms  | 8,000,000/s   |
| 8       | 163 ms    | 4,907,975/s   | 111 ms | 7,207,207/s   |

## Stress Test Results
Total pushed : 1,000,000
Total popped : 1,000,000
No data loss detected    [OK]
No deadlocks detected    [OK]
All items accounted for  [OK]

## Key Concepts

### What is a Lock-Free Queue?
A queue where threads never block each other.
Uses atomic Compare-And-Swap (CAS) operations
instead of locks.

### What is the ABA Problem?
When a pointer changes A->B->A, CAS thinks
nothing changed when it actually did. We prevent
this using a dummy head node separating push
and pop operations.

### Why is Mutex faster here?
At low thread counts, mutex has less overhead.
Lock-free shines at 16+ cores where blocking
becomes expensive.

### What is Memory Ordering?
Controls visibility of operations across threads.
We use memory_order_acquire and memory_order_release
to ensure correct ordering without full sequential
consistency overhead.

## System Requirements
- C++17 or higher
- GCC 16.x (MSYS2 UCRT64 recommended on Windows)
- POSIX threads support


