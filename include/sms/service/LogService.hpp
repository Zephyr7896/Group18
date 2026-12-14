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

struct LogFilter {
    std::string userId;
    std::string role;
    std::string action;
    std::string startTime;
    std::string endTime;
    std::size_t limit = 0;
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
    std::vector<LogEntry> search(const LogFilter& filter) const;
    // 登录记录单独保存在 login_logs.txt，清空操作日志不会删除它。
    std::vector<LogEntry> loginHistory(const std::string& userId, std::size_t limit = 0) const;
    bool clear(std::string& error);

    const std::filesystem::path& logFile() const noexcept { return logFile_; }
    const std::filesystem::path& loginLogFile() const noexcept { return loginLogFile_; }

private:
    std::filesystem::path logFile_;
    std::filesystem::path loginLogFile_;
};

} // namespace sms
