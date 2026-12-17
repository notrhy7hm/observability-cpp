#include "http.hpp"
#include "azure.hpp"
#include "network.hpp"
#include <iomanip>
#include <iostream>
#include <sstream>
#include <uuid/uuid.h>

namespace {
struct Insights {
    std::string key, endpoint = "https://dc.services.visualstudio.com";
    Insights() {
        std::istringstream input(env("APPLICATIONINSIGHTS_CONNECTION_STRING"));
        std::string field;
        while (std::getline(input, field, ';')) {
            if (field.starts_with("InstrumentationKey="))
                key = field.substr(19);
            if (field.starts_with("IngestionEndpoint="))
                endpoint = field.substr(18);
        }
        while (endpoint.ends_with('/'))
            endpoint.pop_back();
        endpoint += "/v2/track";
    }
};
} // namespace

void track(const std::string &route, const std::string &partner, unsigned status, double seconds,
           const std::string &message) {
    static const Insights azure;
    if (azure.key.empty())
        return;
    Json::Value batch(Json::arrayValue);
    auto append = [&](const std::string &type) -> Json::Value & {
        auto &item = batch.append(Json::Value());
        item["name"] = "Microsoft.ApplicationInsights." + type;
        item["iKey"] = azure.key;
        item["time"] = timestamp();
        item["data"]["baseType"] = type + "Data";
        auto &data = item["data"]["baseData"];
        data["ver"] = 2;
        data["properties"]["partner"] = partner;
        data["properties"]["endpoint"] = route;
        data["properties"]["status"] = std::to_string(status);
        return data;
    };
    auto &request = append("Request");
    uuid_t id;
    uuid_generate_random(id);
    char uuid[37];
    uuid_unparse_lower(id, uuid);
    request["id"] = uuid;
    request["name"] = "GET " + route;
    request["responseCode"] = std::to_string(status);
    request["success"] = status < 400;
    std::ostringstream duration;
    duration << "00:00:" << std::setfill('0') << std::setw(9) << std::fixed << std::setprecision(6)
             << seconds;
    request["duration"] = duration.str();

    auto metric = [&](const char *name, double value) {
        auto &point = append("Metric")["metrics"][0];
        point["name"] = name;
        point["value"] = value;
    };
    metric("azure_requests_per_second", 1);
    metric("azure_request_latency_ms", seconds * 1000);
    if (status >= 400)
        metric("azure_request_errors", 1);
    if (status >= 500) {
        auto &exception = append("Exception")["exceptions"][0];
        exception["typeName"] = "ProcessingError";
        exception["message"] = message;
        exception["hasFullStack"] = false;
    }
    auto &trace = append("Message");
    trace["message"] = message;
    trace["severityLevel"] = status >= 400 ? 3 : 1;
    enqueue([url = azure.endpoint, body = encode(batch)] {
        if (!post_json(url, body))
            std::cerr << "Application Insights delivery failed\n";
    });
}
