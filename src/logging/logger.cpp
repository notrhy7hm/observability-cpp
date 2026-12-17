#include "logger.hpp"
#include "http.hpp"
#include "network.hpp"
#include <algorithm>
#include <cstring>
#include <iostream>
#include <sstream>
#include <syncstream>
#include <uuid/uuid.h>

namespace logging {
namespace {
bool has(Channel channels, Channel channel) {
    return (static_cast<int>(channels) & static_cast<int>(channel)) != 0;
}

bool telegram(const std::string &message) {
    Json::Value payload;
    payload["chat_id"] = env("TELEGRAM_CHAT_ID");
    payload["text"] = message;
    return post_json("https://api.telegram.org/bot" + env("TELEGRAM_BOT_TOKEN") + "/sendMessage",
                     encode(payload));
}

size_t read_mail(char *buffer, size_t size, size_t n, void *context) {
    auto &remaining = *static_cast<std::string_view *>(context);
    auto bytes = std::min(size * n, remaining.size());
    std::memcpy(buffer, remaining.data(), bytes);
    remaining.remove_prefix(bytes);
    return bytes;
}

bool email(const std::string &message) {
    auto login = env("SMTP_LOGIN");
    auto to = env("SMTP_TO");
    auto url = env("SMTP_URL", "smtp://smtp.gmail.com:587");
    if ((!url.starts_with("smtp://") && !url.starts_with("smtps://")) ||
        (login + to).find_first_of("\r\n") != std::string::npos)
        return false;
    auto handle = client(url);
    auto curl = handle.get();
    curl_easy_setopt(curl, CURLOPT_USERNAME, login.c_str());
    curl_easy_setopt(curl, CURLOPT_PASSWORD, env("SMTP_PASSWORD").c_str());
    curl_easy_setopt(curl, CURLOPT_USE_SSL, long(CURLUSESSL_ALL));
    curl_easy_setopt(curl, CURLOPT_MAIL_FROM, login.c_str());
    std::istringstream addresses(to);
    curl_slist *recipients = nullptr;
    std::string address;
    while (std::getline(addresses, address, ',')) {
        auto updated = curl_slist_append(recipients, address.c_str());
        if (!updated) {
            curl_slist_free_all(recipients);
            return false;
        }
        recipients = updated;
    }
    std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)> list(recipients, curl_slist_free_all);
    curl_easy_setopt(curl, CURLOPT_MAIL_RCPT, list.get());
    auto body = "From: " + login + "\r\nTo: " + to +
                "\r\nSubject: EXCEPTION\r\nContent-Type: text/plain; charset=UTF-8\r\n\r\n" + message +
                "\r\n";
    std::string_view remaining(body);
    curl_easy_setopt(curl, CURLOPT_READFUNCTION, read_mail);
    curl_easy_setopt(curl, CURLOPT_READDATA, &remaining);
    curl_easy_setopt(curl, CURLOPT_UPLOAD, 1L);
    return curl_easy_perform(curl) == CURLE_OK;
}
} // namespace

Logger Logger::create(Channel requested) {
    auto selected = has(requested, Channel::Console) ? Channel::Console : Channel::None;
    if (has(requested, Channel::Telegram) && env("USE_TELEGRAM_LOGGER") == "true") {
        if (env("TELEGRAM_BOT_TOKEN").empty() || env("TELEGRAM_CHAT_ID").empty())
            std::cerr << "Telegram settings missing, channel disabled\n";
        else
            selected = selected | Channel::Telegram;
    }
    if (has(requested, Channel::Email) && env("USE_EMAIL_LOGGER") == "true") {
        if (env("SMTP_LOGIN").empty() || env("SMTP_PASSWORD").empty() || env("SMTP_TO").empty())
            std::cerr << "SMTP settings missing, channel disabled\n";
        else
            selected = selected | Channel::Email;
    }
    return Logger(selected);
}

void Logger::write(const char *level, const std::string &message) const {
    if (channels == Channel::None)
        return;
    uuid_t id;
    uuid_generate_random(id);
    char uuid[37];
    uuid_unparse_lower(id, uuid);
    auto line = std::string("[") + level + "] Message: " + message + " Log Message Id: " + uuid;
    if (has(channels, Channel::Console))
        std::osyncstream(std::cout) << line << std::endl;
    if (has(channels, Channel::Telegram))
        enqueue([line] {
            if (!telegram(line))
                std::cerr << "Telegram delivery failed\n";
        });
    if (has(channels, Channel::Email))
        enqueue([line] {
            if (!email(line))
                std::cerr << "Email delivery failed\n";
        });
}
} // namespace logging
