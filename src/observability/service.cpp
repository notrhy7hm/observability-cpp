#include "azure.hpp"
#include "service.hpp"
#include "logger.hpp"
#include "metrics.hpp"
#include <chrono>
#include <iomanip>
#include <iostream>
#include <map>
#include <mutex>
#include <random>
#include <sstream>
#include <syncstream>
#include <thread>

namespace {
std::map<std::string, unsigned long> partners;
std::mutex mutex;

void log_event(const std::string &message, const std::string &partner, bool error = false) {
    Json::Value event;
    event["timestamp"] = timestamp();
    event["level"] = error ? "error" : "info";
    event["message"] = message;
    event["partner"] = partner;
    auto line = encode(event);
    std::osyncstream(std::cout) << line << std::endl;
    using namespace logging;
    static const Logger custom = Logger::create(env("USE_CUSTOM_LOGGER", "true") == "true"
                                                    ? Channel::Console | Channel::Telegram | Channel::Email
                                                    : Channel::None);
    if (error)
        custom.error(line);
    else
        custom.info(line);
}

} // namespace

Response handle(const Request &req) {
    if (req.path == "/metrics") {
        size_t active;
        {
            std::lock_guard lock(mutex);
            active = partners.size();
        }
        return {200, metrics(active), "text/plain; version=0.0.4; charset=utf-8"};
    }

    using namespace std::chrono;
    auto start = steady_clock::now();
    auto partner = req.query("partner", "unknown");
    Json::Value body;
    body["partner"] = partner;
    unsigned status = 200;

    if (req.path == "/call") {
        unsigned long number;
        {
            std::lock_guard lock(mutex);
            number = ++partners[partner];
        }
        log_event("Processing request for partner", partner);
        if (req.query("error") == "true") {
            status = 500;
            body["error"] = "Internal Server Error";
            body["message"] = "Error triggered by error=true query parameter";
        } else {
            thread_local std::mt19937 random(std::random_device{}());
            auto delay = milliseconds(std::uniform_int_distribution<>(0, 2000)(random));
            std::this_thread::sleep_for(delay);
            std::ostringstream time;
            time << std::fixed << std::setprecision(3) << duration<double>(delay).count() << "s";
            body["success"] = true;
            body["message"] = "Success " + std::to_string(number);
            body["processingTime"] = time.str();
            body["type"] = delay > 1s ? "slow_request" : "fast_request";
        }
    } else if (req.path == "/nocall") {
        log_event("Removing partner", partner);
        bool removed;
        {
            std::lock_guard lock(mutex);
            removed = partners.erase(partner) > 0;
        }
        if (!removed)
            status = 404;
        body["success"] = removed;
        body["message"] = "Partner " + partner + (removed ? " removed successfully" : " not found");
    } else if (req.path == "/infinite-loop") {
        status = 500;
        body["error"] = "Internal Server Error";
        body["message"] = "INFINITE LOOP (simulated)";
    } else {
        return {404, R"({"error":"Not Found"})"};
    }
    auto message = body["message"].asString();
    if (status >= 400)
        log_event(message, partner, true);
    auto elapsed = duration<double>(steady_clock::now() - start).count();
    record(req.path, status, elapsed);
    track(req.path, partner, status, elapsed, message);
    return Response::json(status, body);
}
