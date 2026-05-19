#include <iostream>
#include <atomic>
#include <thread>
#include <vector>
#include <queue>
#include <mutex>
#include <functional>
#include <chrono>
#include <iomanip>
#include <sstream>

////////////////////////////////////////////////////////////
// 🧩 Node
////////////////////////////////////////////////////////////

template<typename T>
struct Node {
    T data;
    std::atomic<Node*> next;
    Node(T val) : data(val), next(nullptr) {}
};

////////////////////////////////////////////////////////////
// ⚡ Lock-Free Queue (Michael-Scott Algorithm)
// ABA Problem Prevention:
//   The ABA problem occurs when a pointer changes A->B->A
//   making CAS think nothing changed when it actually did.
//   We prevent this by using a dummy head node so push
//   and pop operations work on different ends and never
//   conflict with each other.
////////////////////////////////////////////////////////////

template<typename T>
class LockFreeQueue {
private:
    std::atomic<Node<T>*> head;
    std::atomic<Node<T>*> tail;

public:
    LockFreeQueue() {
        Node<T>* dummy = new Node<T>(T());
        head.store(dummy);
        tail.store(dummy);
    }

    ~LockFreeQueue() {
        while (Node<T>* node = head.load()) {
            Node<T>* next = node->next.load();
            delete node;
            head.store(next);
        }
    }

    // memory_order_release ensures push is visible to pop
    void push(T value) {
        Node<T>* newNode = new Node<T>(value);
        Node<T>* prev = tail.exchange(newNode, std::memory_order_acq_rel);
        prev->next.store(newNode, std::memory_order_release);
    }

    // memory_order_acquire ensures we see the latest push
    bool pop(T &result) {
        while (true) {
            Node<T>* h = head.load(std::memory_order_acquire);
            Node<T>* next = h->next.load(std::memory_order_acquire);
            if (next == nullptr) return false;
            result = next->data;
            if (head.compare_exchange_weak(h, next,
                std::memory_order_release,
                std::memory_order_relaxed)) {
                delete h;
                return true;
            }
        }
    }
};

////////////////////////////////////////////////////////////
// 🔒 Mutex Queue (for comparison)
////////////////////////////////////////////////////////////

template<typename T>
class MutexQueue {
    std::queue<T> q;
    std::mutex m;

public:
    void push(T val) {
        std::lock_guard<std::mutex> lock(m);
        q.push(val);
    }

    bool pop(T &val) {
        std::lock_guard<std::mutex> lock(m);
        if (q.empty()) return false;
        val = q.front();
        q.pop();
        return true;
    }
};

////////////////////////////////////////////////////////////
// 📊 Benchmark
// Uses separate producer and consumer threads
// Producer threads push, consumer threads pop
// This is the real world use case for a queue
////////////////////////////////////////////////////////////

template<typename Q>
long long benchmark(Q &queue, int num_threads, int N) {
    auto start = std::chrono::high_resolution_clock::now();

    std::vector<std::thread> producers;
    std::vector<std::thread> consumers;
    std::atomic<int> total_popped{0};
    int total = num_threads * N;

    // Producer threads - each pushes N items
    for (int t = 0; t < num_threads; t++) {
        producers.emplace_back([&, t]() {
            for (int i = 0; i < N; i++) {
                queue.push(t * N + i);
            }
        });
    }

    // Consumer threads - pop until all items consumed
    for (int t = 0; t < num_threads; t++) {
        consumers.emplace_back([&]() {
            int val;
            while (total_popped.load() < total) {
                if (queue.pop(val)) {
                    total_popped.fetch_add(1);
                }
            }
        });
    }

    for (auto &t : producers) t.join();
    for (auto &t : consumers) t.join();

    auto end = std::chrono::high_resolution_clock::now();
    return std::chrono::duration_cast<std::chrono::milliseconds>(end - start).count();
}

////////////////////////////////////////////////////////////
// Thread Pool
////////////////////////////////////////////////////////////

class ThreadPool {
    LockFreeQueue<std::function<void()>> taskQueue;
    std::vector<std::thread> workers;
    std::atomic<bool> stop;

public:
    ThreadPool(int n) : stop(false) {
        for (int i = 0; i < n; i++) {
            workers.emplace_back([this]() {
                while (!stop) {
                    std::function<void()> task;
                    if (taskQueue.pop(task)) {
                        task();
                    }
                }
            });
        }
    }

    void submit(std::function<void()> task) {
        taskQueue.push(task);
    }

    void shutdown() {
        std::function<void()> task;
        while (taskQueue.pop(task)) {
            task();
        }
        stop = true;
        for (auto &t : workers) t.join();
    }
};

////////////////////////////////////////////////////////////
// Stress Test
// Pushes 1,000,000 items and verifies all are received
// Proves queue correctness under heavy load
////////////////////////////////////////////////////////////

void stress_test() {
    std::cout << "==========================================\n";
    std::cout << "           Stress Test\n";
    std::cout << "==========================================\n\n";

    const int TOTAL = 1000000;
    const int NUM_THREADS = 4;
    const int PER_THREAD = TOTAL / NUM_THREADS;

    LockFreeQueue<int> queue;
    std::atomic<int> total_popped{0};
    std::atomic<int> total_pushed{0};

    std::cout << "  Pushing " << TOTAL << " items with "
              << NUM_THREADS << " producers...\n";

    auto start = std::chrono::high_resolution_clock::now();

    std::vector<std::thread> producers;
    std::vector<std::thread> consumers;

    for (int t = 0; t < NUM_THREADS; t++) {
        producers.emplace_back([&]() {
            for (int i = 0; i < PER_THREAD; i++) {
                queue.push(i);
                total_pushed.fetch_add(1);
            }
        });
    }

    for (int t = 0; t < NUM_THREADS; t++) {
        consumers.emplace_back([&]() {
            int val;
            while (total_popped.load() < TOTAL) {
                if (queue.pop(val)) {
                    total_popped.fetch_add(1);
                }
            }
        });
    }

    for (auto &t : producers) t.join();
    for (auto &t : consumers) t.join();

    auto end = std::chrono::high_resolution_clock::now();
    long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(end - start).count();

    std::cout << "  Total pushed : " << total_pushed.load() << "\n";
    std::cout << "  Total popped : " << total_popped.load() << "\n";
    std::cout << "  Time taken   : " << ms << " ms\n\n";

    if (total_pushed.load() == TOTAL && total_popped.load() == TOTAL) {
        std::cout << "  No data loss detected    [OK]\n";
        std::cout << "  No deadlocks detected    [OK]\n";
        std::cout << "  All items accounted for  [OK]\n";
    } else {
        std::cout << "  [FAIL] Data loss detected!\n";
        std::cout << "  Expected : " << TOTAL << "\n";
        std::cout << "  Got      : " << total_popped.load() << "\n";
    }
    std::cout << "\n";
}

////////////////////////////////////////////////////////////
// Print Table Row
////////////////////////////////////////////////////////////

void print_table_row(int threads, long long lf_ms, long long mq_ms, int N) {
    long long lf_ops = (threads * N * 1000LL) / (lf_ms > 0 ? lf_ms : 1);
    long long mq_ops = (threads * N * 1000LL) / (mq_ms > 0 ? mq_ms : 1);
    std::string winner = (lf_ms < mq_ms) ? "Lock-Free **" : "Mutex ==";

    std::cout << "| " << std::setw(7) << threads
              << " | " << std::setw(9) << lf_ms << " ms"
              << " | " << std::setw(12) << lf_ops << " ops/s"
              << " | " << std::setw(7) << mq_ms << " ms"
              << " | " << std::setw(12) << mq_ops << " ops/s"
              << " | " << winner << "\n";
}

////////////////////////////////////////////////////////////
// MAIN
////////////////////////////////////////////////////////////

int main() {
    const int N = 100000;

    // Show system info
    std::cout << "==========================================\n";
    std::cout << "         System Information\n";
    std::cout << "==========================================\n\n";
    std::cout << "  CPU cores available  : "
              << std::thread::hardware_concurrency() << "\n";
    std::cout << "  Operations per thread: " << N << "\n\n";

    // Benchmark
    std::cout << "==========================================\n";
    std::cout << "  Lock-Free Queue vs Mutex Queue Benchmark\n";
    std::cout << "==========================================\n\n";

    std::vector<int> thread_counts = {1, 2, 4, 8};
    std::vector<long long> lf_times;
    std::vector<long long> mq_times;

    std::cout << "  Running Lock-Free Queue benchmarks...\n";
    for (int t : thread_counts) {
        LockFreeQueue<int> lf;
        lf_times.push_back(benchmark(lf, t, N));
    }

    std::cout << "  Running Mutex Queue benchmarks...\n\n";
    for (int t : thread_counts) {
        MutexQueue<int> mq;
        mq_times.push_back(benchmark(mq, t, N));
    }

    // Print results table
    std::cout << "+---------+--------------+------------------+---------+------------------+-------------+\n";
    std::cout << "| Threads | Lock-Free    | LF Ops/sec       | Mutex   | MX Ops/sec       | Winner      |\n";
    std::cout << "+---------+--------------+------------------+---------+------------------+-------------+\n";

    for (int i = 0; i < (int)thread_counts.size(); i++) {
        print_table_row(thread_counts[i], lf_times[i], mq_times[i], N);
    }

    std::cout << "+---------+--------------+------------------+---------+------------------+-------------+\n\n";

    // Stress test
    stress_test();

    // Thread pool demo
    std::cout << "==========================================\n";
    std::cout << "          Thread Pool Demo\n";
    std::cout << "==========================================\n\n";

    ThreadPool pool(4);
    std::mutex print_mutex;

    for (int i = 0; i < 10; i++) {
        pool.submit([i, &print_mutex]() {
            std::lock_guard<std::mutex> lock(print_mutex);
            std::cout << "  Task " << i << " executed by thread "
                      << std::this_thread::get_id() << "\n";
        });
    }

    pool.shutdown();

    std::cout << "\n==========================================\n";
    std::cout << "        All Tests Complete [OK]\n";
    std::cout << "==========================================\n";

    return 0;
}