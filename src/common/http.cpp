#include "http.hpp"
#include <csignal>
#include <cstdlib>
#include <ctime>
#include <iostream>
#include <thread>

std::string env(const char *name, std::string fallback) {
    auto value = std::getenv(name);
    return value && *value ? value : fallback;
}

std::string encode(const Json::Value &value) {
    Json::StreamWriterBuilder writer;
    writer["indentation"] = "";
    writer["emitUTF8"] = true;
    return Json::writeString(writer, value);
}

std::string timestamp() {
    auto now = std::time(nullptr);
    std::tm utc{};
    gmtime_r(&now, &utc);
    char out[32];
    std::strftime(out, sizeof out, "%FT%TZ", &utc);
    return out;
}

std::string Request::query(const char *key, std::string fallback) const {
    auto value = MHD_lookup_connection_value(connection, MHD_GET_ARGUMENT_KIND, key);
    return value && *value ? value : fallback;
}

Response Response::json(unsigned status, const Json::Value &value) { return {status, encode(value)}; }

namespace {
volatile std::sig_atomic_t stopped = 0;
void stop(int) { stopped = 1; }

MHD_Result dispatch(void *context, MHD_Connection *conn, const char *path, const char *method, const char *,
                    const char *, size_t *, void **) {
    Response reply{405, R"({"error":"Method Not Allowed"})"};
    try {
        if (std::string_view(method) == "GET")
            reply = (*static_cast<Handler *>(context))({conn, path});
    } catch (...) {
        reply = {500, R"({"error":"Internal Server Error"})"};
    }
    auto response =
        MHD_create_response_from_buffer(reply.body.size(), reply.body.data(), MHD_RESPMEM_MUST_COPY);
    if (!response)
        return MHD_NO;
    MHD_add_response_header(response, MHD_HTTP_HEADER_CONTENT_TYPE, reply.type);
    auto result = MHD_queue_response(conn, reply.status, response);
    MHD_destroy_response(response);
    return result;
}
} // namespace

MHD_Daemon *start_server(Handler &handler, unsigned short port, unsigned flags) {
    return MHD_start_daemon(MHD_USE_INTERNAL_POLLING_THREAD | MHD_USE_THREAD_PER_CONNECTION | flags, port,
                            nullptr, nullptr, dispatch, &handler, MHD_OPTION_CONNECTION_LIMIT, 256u,
                            MHD_OPTION_CONNECTION_TIMEOUT, 15u, MHD_OPTION_END);
}

int serve(Handler handler, int default_port) {
    auto port = env("PORT", std::to_string(default_port));
    if (port.size() > 5 || port.find_first_not_of("0123456789") != std::string::npos || std::stoi(port) < 1 ||
        std::stoi(port) > 65535) {
        std::cerr << "Invalid PORT\n";
        return 1;
    }
    std::signal(SIGINT, stop);
    std::signal(SIGTERM, stop);
    auto server = start_server(handler, std::stoi(port));
    if (!server) {
        std::cerr << "Cannot listen on port " << port << '\n';
        return 1;
    }
    std::cout << "Listening on port " << port << std::endl;
    while (!stopped)
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    MHD_stop_daemon(server);
    return 0;
}
