#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace sms {

struct LogEntry {
    std::string time;
    std::string userId;
    std::string role;
    std::string action;
    std::string detail;
};

// 操作日志。每行保存为 timestamp|userId|role|action|detail。
class LogService {
public:
    explicit LogService(std::filesystem::path logFile);

    bool log(const std::string& userId, const std::string& role,
             const std::string& action, const std::string& detail);
    std::vector<LogEntry> readAll() const;
    std::vector<LogEntry> query(const std::string& userId = "", const std::string& action = "",
                                std::size_t limit = 0) const;
    bool clear(std::string& error);

    const std::filesystem::path& logFile() const noexcept { return logFile_; }

private:
    std::filesystem::path logFile_;
};

} // namespace sms
