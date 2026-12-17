#include "azure.hpp"
#include "logger.hpp"
#include "network.hpp"
#include <iostream>
#include <json/json.h>
#include <sstream>

// Replace the network object from the static archive. No data leaves this test.
std::string target;
Json::Value payload;
void enqueue(std::function<void()> job) { job(); }
Curl client(const std::string &) { throw std::runtime_error("unexpected network call"); }
bool post_json(const std::string &url, const std::string &body) {
    target = url;
    std::istringstream input(body);
    input >> payload;
    return true;
}

int main() {
    using namespace logging;
    std::ostringstream logs;
    auto previous = std::cout.rdbuf(logs.rdbuf());
    Logger::create(Channel::Console | Channel::Telegram).critical("test");
    std::cout.rdbuf(previous);
    if (target != "https://api.telegram.org/bottest/sendMessage" || payload["chat_id"] != "123" ||
        payload["text"].asString() + "\n" != logs.str() ||
        !logs.str().starts_with("[CRITICAL] Message: test Log Message Id: "))
        return 1;
    track("/call", "demo", 500, 0.125, "test failure");
    if (target != "https://example.invalid/v2/track" || payload.size() != 6) {
        std::cerr << "Unexpected telemetry endpoint or event count\n";
        return 1;
    }
    for (auto &event : payload) {
        if (event["iKey"] != "test-key" || event["data"]["baseData"]["properties"]["partner"] != "demo")
            return 1;
    }
    auto &request = payload[0]["data"]["baseData"];
    if (request["duration"] != "00:00:00.125000" || request["success"].asBool() ||
        payload[2]["data"]["baseData"]["metrics"][0]["value"].asDouble() != 125)
        return 1;
}
