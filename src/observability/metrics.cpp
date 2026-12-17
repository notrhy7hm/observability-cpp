#include "metrics.hpp"
#include <array>
#include <cstdint>
#include <ctime>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <unistd.h>

namespace {
constexpr std::array limits{0.001, 0.01, 0.1, 0.5, 1., 2., 5., 10.};
struct Stats {
    std::map<unsigned, uint64_t> statuses;
    std::array<uint64_t, limits.size()> buckets{};
    uint64_t count = 0;
    double sum = 0;
};
std::mutex mutex;
std::map<std::string, Stats> routes;
uint64_t errors = 0;
} // namespace

void record(const std::string &route, unsigned status, double seconds) {
    std::lock_guard lock(mutex);
    auto &stats = routes[route];
    stats.statuses[status]++;
    if (status >= 400)
        ++errors;
    stats.count++;
    stats.sum += seconds;
    for (size_t i = 0; i < limits.size(); ++i)
        if (seconds <= limits[i])
            ++stats.buckets[i];
}

std::string metrics(size_t active) {
    std::ostringstream out;
    out << "# TYPE active_partners_current gauge\nactive_partners_current " << active
        << "\n# TYPE service_heartbeat gauge\nservice_heartbeat " << std::time(nullptr)
        << "\n# TYPE process_cpu_seconds_total counter\nprocess_cpu_seconds_total "
        << double(std::clock()) / CLOCKS_PER_SEC << '\n';
    long pages, resident;
    if (std::ifstream("/proc/self/statm") >> pages >> resident)
        out << "# TYPE process_resident_memory_bytes gauge\nprocess_resident_memory_bytes "
            << resident * sysconf(_SC_PAGESIZE) << '\n';

    std::lock_guard lock(mutex);
    out << "# TYPE application_errors_total "
           "counter\napplication_errors_total{error_type=\"processing_error\"} "
        << errors << "\n# TYPE http_requests_total counter\n";
    for (auto &[route, stats] : routes)
        for (auto [status, count] : stats.statuses)
            out << "http_requests_total{method=\"GET\",route=\"" << route << "\",status=\"" << status
                << "\"} " << count << '\n';

    out << "# TYPE http_request_duration_seconds histogram\n";
    for (auto &[route, stats] : routes) {
        auto prefix = "http_request_duration_seconds_bucket{method=\"GET\",route=\"" + route + "\",le=\"";
        for (size_t i = 0; i < limits.size(); ++i)
            out << prefix << limits[i] << "\"} " << stats.buckets[i] << '\n';
        out << prefix << "+Inf\"} " << stats.count << '\n';
        auto labels = "{method=\"GET\",route=\"" + route + "\"} ";
        out << "http_request_duration_seconds_sum" << labels << stats.sum << '\n'
            << "http_request_duration_seconds_count" << labels << stats.count << '\n';
    }
    return out.str();
}
