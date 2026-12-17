#include "demo.hpp"
#include "logger.hpp"

Response demo(const Request &req) {
    using namespace logging;
    if (req.path != "/api/Dummy/custom-logger" && req.path != "/api/dummy/custom-logger")
        return {404, R"({"error":"Not Found"})"};
    Logger::create(Channel::Console).info("This is a Console-only logger test message");
    Logger::create(Channel::Telegram).info("This is a Telegram-only logger test message");
    Logger::create(Channel::Console | Channel::Email).info("This is a Console and Email logger test message");
    Json::Value body;
    body["message"] = "Custom loggers tested successfully";
    for (auto name : {"Console-only logger", "Telegram-only logger", "Console and Email logger"})
        body["loggers"].append(name);
    return Response::json(200, body);
}
