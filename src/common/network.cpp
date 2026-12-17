#include "network.hpp"
#include <condition_variable>
#include <iostream>
#include <mutex>
#include <queue>
#include <thread>

namespace {
struct Network {
    Network() {
        if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK)
            throw std::runtime_error("curl initialization failed");
    }
    ~Network() { curl_global_cleanup(); }
} network;

class Worker {
    std::mutex mutex;
    std::condition_variable ready;
    std::queue<std::function<void()>> jobs;
    bool stopping = false;
    std::thread thread{[this] {
        std::unique_lock lock(mutex);
        while (true) {
            ready.wait(lock, [this] { return stopping || !jobs.empty(); });
            if (stopping)
                return;
            auto job = std::move(jobs.front());
            jobs.pop();
            lock.unlock();
            try {
                job();
            } catch (...) {
                std::cerr << "Delivery failed\n";
            }
            lock.lock();
        }
    }};

  public:
    void push(std::function<void()> job) {
        std::lock_guard lock(mutex);
        if (jobs.size() >= 512) {
            std::cerr << "Delivery queue full, dropping event\n";
            return;
        }
        jobs.push(std::move(job));
        ready.notify_one();
    }
    ~Worker() {
        {
            std::lock_guard lock(mutex);
            stopping = true;
        }
        ready.notify_one();
        thread.join();
    }
};
} // namespace

void enqueue(std::function<void()> job) {
    static Worker worker;
    worker.push(std::move(job));
}

Curl client(const std::string &url) {
    Curl handle(curl_easy_init(), curl_easy_cleanup);
    if (!handle)
        throw std::runtime_error("curl handle unavailable");
    curl_easy_setopt(handle.get(), CURLOPT_URL, url.c_str());
    curl_easy_setopt(handle.get(), CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(handle.get(), CURLOPT_TIMEOUT, 5L);
    curl_easy_setopt(handle.get(), CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(
        handle.get(), CURLOPT_WRITEFUNCTION,
        +[](char *, size_t size, size_t count, void *) { return size * count; });
    return handle;
}

bool post_json(const std::string &url, const std::string &body) {
    auto handle = client(url);
    auto headers = curl_slist_append(nullptr, "Content-Type: application/json");
    curl_easy_setopt(handle.get(), CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(handle.get(), CURLOPT_POSTFIELDS, body.c_str());
    auto result = curl_easy_perform(handle.get());
    long status = 0;
    curl_easy_getinfo(handle.get(), CURLINFO_RESPONSE_CODE, &status);
    curl_slist_free_all(headers);
    return result == CURLE_OK && status >= 200 && status < 300 && status != 206;
}
