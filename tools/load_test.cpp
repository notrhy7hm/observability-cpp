#include "network.hpp"
#include <algorithm>
#include <chrono>
#include <future>
#include <iostream>
#include <random>
#include <thread>
#include <vector>

using namespace std::chrono;
struct Result {
    bool ok;
    double ms;
};

Result request(int id, bool remove) {
    auto partner = "partner_" + std::to_string(id);
    auto handle =
        client("http://localhost:3000/" + std::string(remove ? "nocall" : "call") + "?partner=" + partner);
    std::string body;
    curl_easy_setopt(handle.get(), CURLOPT_FAILONERROR, 0L);
    curl_easy_setopt(
        handle.get(), CURLOPT_WRITEFUNCTION, +[](char *data, size_t size, size_t n, void *target) {
            static_cast<std::string *>(target)->append(data, size * n);
            return size * n;
        });
    curl_easy_setopt(handle.get(), CURLOPT_WRITEDATA, &body);
    auto start = steady_clock::now();
    auto result = curl_easy_perform(handle.get());
    long status = 0;
    curl_easy_getinfo(handle.get(), CURLINFO_RESPONSE_CODE, &status);
    return {result == CURLE_OK && status == (remove ? 404 : 200) && body.find(partner) != std::string::npos,
            duration<double, std::milli>(steady_clock::now() - start).count()};
}

int main(int argc, char **argv) {
    bool quick = argc == 2 && std::string_view(argv[1]) == "--quick";
    std::mt19937 random(std::random_device{}());
    std::bernoulli_distribution remove(0.2);
    std::vector<std::future<Result>> pending;
    std::vector<double> times;
    int failed = 0;
    auto collect = [&](auto &future) {
        auto result = future.get();
        times.push_back(result.ms);
        failed += !result.ok;
    };
    auto start = steady_clock::now();
    int base = std::uniform_int_distribution<>(0, 1000000000)(random);
    for (int i = 0; i < (quick ? 500 : 3000); ++i) {
        std::this_thread::sleep_until(start + i * 20ms);
        if (pending.size() == 100) {
            collect(pending.front());
            pending.erase(pending.begin());
        }
        pending.push_back(std::async(std::launch::async, request, base + i, remove(random)));
    }
    for (auto &future : pending)
        collect(future);
    std::sort(times.begin(), times.end());
    auto p95 = times[times.size() * 95 / 100 - 1];
    std::cout << times.size() << " requests, " << failed << " unexpected responses, p95 " << p95 << " ms\n";
    return failed > 0 || p95 >= (quick ? 3000 : 2000);
}
