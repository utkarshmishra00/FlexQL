#pragma once

#include <vector>
#include <queue>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <functional>
#include <stdexcept>

namespace flexql {
namespace concurrency {

class ThreadPool {
public:
    // Constructor launches the specified number of worker threads
    explicit ThreadPool(size_t num_threads) : stop(false) {
        for(size_t i = 0; i < num_threads; ++i) {
            workers.emplace_back([this] {
                while(true) {
                    std::function<void()> task;

                    {
                        // Lock the queue to safely check for tasks
                        std::unique_lock<std::mutex> lock(this->queue_mutex);
                        
                        // Wait until there is a task OR the pool is stopping
                        this->condition.wait(lock, [this] { 
                            return this->stop || !this->tasks.empty(); 
                        });

                        // If stopping and queue is empty, exit the thread
                        if(this->stop && this->tasks.empty()) {
                            return;
                        }

                        // Grab the next task
                        task = std::move(this->tasks.front());
                        this->tasks.pop();
                    } // Mutex is automatically released here

                    // Execute the task outside the lock!
                    task();
                }
            });
        }
    }

    // Add new work to the pool
    template<class F>
    void enqueue(F&& f) {
        {
            std::unique_lock<std::mutex> lock(queue_mutex);
            if(stop) {
                throw std::runtime_error("Cannot enqueue on a stopped ThreadPool");
            }
            // Wrap the function in a generic void() task and push it
            tasks.emplace(std::forward<F>(f));
        }
        // Wake up exactly one waiting worker
        condition.notify_one();
    }

    // Destructor cleanly shuts down all threads
    ~ThreadPool() {
        {
            std::unique_lock<std::mutex> lock(queue_mutex);
            stop = true;
        }
        
        // Wake up all threads so they can check the 'stop' flag and exit
        condition.notify_all();
        
        // Wait for all active tasks to finish
        for(std::thread &worker: workers) {
            if(worker.joinable()) {
                worker.join();
            }
        }
    }

    // Disable copy/move to prevent accidental thread duplication
    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;

private:
    std::vector<std::thread> workers;
    std::queue<std::function<void()>> tasks;
    
    std::mutex queue_mutex;
    std::condition_variable condition;
    bool stop;
};

} // namespace concurrency
} // namespace flexql