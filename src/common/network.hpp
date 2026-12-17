#pragma once
#include <curl/curl.h>
#include <functional>
#include <memory>
#include <string>

using Curl = std::unique_ptr<CURL, decltype(&curl_easy_cleanup)>;
Curl client(const std::string &url);
bool post_json(const std::string &url, const std::string &body);
void enqueue(std::function<void()> job);
