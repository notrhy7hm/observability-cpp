#pragma once
#include <json/json.h>
#include <microhttpd.h>
#include <string>

std::string env(const char *name, std::string fallback = {});
std::string encode(const Json::Value &value);
std::string timestamp();

struct Request {
    MHD_Connection *connection;
    std::string path;
    std::string query(const char *key, std::string fallback = {}) const;
};

struct Response {
    unsigned status;
    std::string body;
    const char *type = "application/json";
    static Response json(unsigned status, const Json::Value &value);
};

using Handler = Response (*)(const Request &);
int serve(Handler handler, int default_port);
MHD_Daemon *start_server(Handler &handler, unsigned short port, unsigned flags = 0);
