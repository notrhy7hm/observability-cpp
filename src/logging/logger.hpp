#pragma once
#include <string>

namespace logging {
enum class Channel { None = 0, Console = 1, Telegram = 2, Email = 4 };
constexpr Channel operator|(Channel a, Channel b) {
    return static_cast<Channel>(static_cast<int>(a) | static_cast<int>(b));
}

class Logger {
    Channel channels;
    explicit Logger(Channel selected) : channels(selected) {}
    void write(const char *level, const std::string &message) const;

  public:
    static Logger create(Channel requested);
    void info(const std::string &message) const { write("INFO", message); }
    void error(const std::string &message) const { write("ERROR", message); }
    void critical(const std::string &message) const { write("CRITICAL", message); }
};
} // namespace logging
