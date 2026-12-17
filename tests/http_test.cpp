#include "service.hpp"
#include "demo.hpp"
#include "logger.hpp"
#include <iostream>
#include <memory>
#include <netinet/in.h>
#include <sstream>
#include <sys/socket.h>
#include <unistd.h>


void check(bool pass, const std::string &detail) {
    if (!pass)
        throw std::runtime_error(detail);
}

class Server {
    Handler handler;
    std::unique_ptr<MHD_Daemon, decltype(&MHD_stop_daemon)> daemon;

  public:
    explicit Server(Handler h)
        : handler(h), daemon(start_server(handler, 0, MHD_USE_NO_LISTEN_SOCKET), MHD_stop_daemon) {
        check(daemon != nullptr, "server startup");
    }
    std::string get(std::string path, int status) {
        int fd[2];
        check(socketpair(AF_UNIX, SOCK_STREAM, 0, fd) == 0, "socketpair");
        sockaddr_in address{};
        address.sin_family = AF_INET;
        check(MHD_add_connection(daemon.get(), fd[0], reinterpret_cast<sockaddr *>(&address),
                                 sizeof address) == MHD_YES,
              "add connection");
        auto request = "GET " + path + " HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n";
        check(write(fd[1], request.data(), request.size()) == ssize_t(request.size()), "write");
        std::string response;
        char data[4096];
        ssize_t size;
        while ((size = read(fd[1], data, sizeof data)) > 0)
            response.append(data, size);
        close(fd[1]);
        check(response.starts_with("HTTP/1.1 " + std::to_string(status)), path + ": " + response);
        return response.substr(response.find("\r\n\r\n") + 4);
    }
    Json::Value json(std::string path, int status) {
        std::istringstream input(get(path, status));
        Json::Value body;
        input >> body;
        return body;
    }
};

int main() {
    Server app(handle), sample(demo);
    std::ostringstream logs;
    auto previous = std::cout.rdbuf(logs.rdbuf());
    auto call = app.json("/call?partner=a%22b", 200);
    check(call["partner"] == "a\"b" && call["message"] == "Success 1", "call");
    check(app.json("/call?error=true", 500)["partner"] == "unknown", "default partner");
    check(app.get("/metrics", 200).find("active_partners_current 2\n") != std::string::npos, "active");
    check(app.json("/nocall?partner=a%22b", 200)["success"].asBool(), "remove");
    check(!app.json("/nocall?partner=a%22b", 404)["success"].asBool(), "remove missing");
    app.get("/infinite-loop", 500);
    app.get("/missing", 404);
    auto metrics = app.get("/metrics", 200);
    for (auto line :
         {"active_partners_current 1", "application_errors_total{error_type=\"processing_error\"} 3",
          "http_requests_total{method=\"GET\",route=\"/call\",status=\"500\"} 1",
          "http_request_duration_seconds_bucket{method=\"GET\",route=\"/call\",le=\"+Inf\"} 2"})
        check(metrics.find(std::string(line) + "\n") != std::string::npos, line);
    std::cout.rdbuf(previous);
    check(logs.str().starts_with("{") && logs.str().find("\"level\":\"error\"") != std::string::npos,
          "JSON logs");
    bool custom = env("USE_CUSTOM_LOGGER") == "true";
    for (auto token : {"[INFO]", "[ERROR]", "Log Message Id: "})
        check((logs.str().find(token) != std::string::npos) == custom, token);
    check(sample.json("/api/Dummy/custom-logger", 200)["loggers"].size() == 3, "logger demo");
    logging::Logger::create(logging::Channel::Console).critical("test");
}
