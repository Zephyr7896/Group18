#include "sms/service/LogService.hpp"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <utility>

namespace sms {
namespace {

std::string sanitizeField(std::string text) {
    for (char& ch : text) {
        if (ch == '|' || ch == '\n' || ch == '\r') ch = ' ';
    }
    return text;
}

std::string currentTimestamp() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t time = std::chrono::system_clock::to_time_t(now);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &time);
#else
    localtime_r(&time, &local);
#endif
    std::ostringstream out;
    out << std::put_time(&local, "%Y-%m-%d %H:%M:%S");
    return out.str();
}

std::vector<std::string> split(const std::string& line) {
    std::vector<std::string> fields;
    std::size_t start = 0;
    while (true) {
        const std::size_t pos = line.find('|', start);
        if (pos == std::string::npos) {
            fields.push_back(line.substr(start));
            break;
        }
        fields.push_back(line.substr(start, pos - start));
        start = pos + 1;
    }
    return fields;
}

std::vector<LogEntry> readEntries(const std::filesystem::path& file) {
    std::vector<LogEntry> entries;
    std::ifstream in(file);
    if (!in) return entries;

    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        const auto fields = split(line);
        if (fields.size() < 5) continue;
        entries.push_back(LogEntry{fields[0], fields[1], fields[2], fields[3], fields[4]});
    }
    return entries;
}

std::string normalizeStart(std::string time) {
    if (time.size() == 10) time += " 00:00:00";
    return time;
}

std::string normalizeEnd(std::string time) {
    if (time.size() == 10) time += " 23:59:59";
    return time;
}

std::vector<LogEntry> filterEntries(const std::vector<LogEntry>& entries, const LogFilter& filter) {
    const std::string start = normalizeStart(filter.startTime);
    const std::string end = normalizeEnd(filter.endTime);
    std::vector<LogEntry> result;
    for (const auto& entry : entries) {
        if (!filter.userId.empty() && entry.userId != filter.userId) continue;
        if (!filter.role.empty() && entry.role != filter.role) continue;
        if (!filter.action.empty() && entry.action != filter.action) continue;
        if (!start.empty() && entry.time < start) continue;
        if (!end.empty() && entry.time > end) continue;
        result.push_back(entry);
    }
    if (filter.limit > 0 && result.size() > filter.limit) {
        result.erase(result.begin(),
                     result.end() - static_cast<std::ptrdiff_t>(filter.limit));
    }
    std::reverse(result.begin(), result.end());
    return result;
}

bool appendEntry(const std::filesystem::path& file, const LogEntry& entry) {
    std::error_code ec;
    std::filesystem::create_directories(file.parent_path(), ec);
    if (ec) return false;
    std::ofstream out(file, std::ios::binary | std::ios::app);
    if (!out) return false;
    out << entry.time << '|' << entry.userId << '|' << entry.role << '|'
        << entry.action << '|' << entry.detail << '\n';
    return static_cast<bool>(out);
}

} // namespace

LogService::LogService(std::filesystem::path logFile)
    : logFile_(std::move(logFile)),
      loginLogFile_(logFile_.parent_path() / "login_logs.txt") {}

bool LogService::log(const std::string& userId, const std::string& role,
                     const std::string& action, const std::string& detail) {
    const LogEntry entry{currentTimestamp(), sanitizeField(userId), sanitizeField(role),
                         sanitizeField(action), sanitizeField(detail)};
    bool ok = appendEntry(logFile_, entry);
    if (action == "登录") {
        // 登录记录与操作日志分开保存，管理员清空操作日志不会影响学生查看登录记录。
        ok = appendEntry(loginLogFile_, entry) && ok;
    }
    return ok;
}

std::vector<LogEntry> LogService::readAll() const {
    return readEntries(logFile_);
}

std::vector<LogEntry> LogService::query(const std::string& userId, const std::string& action,
                                         std::size_t limit) const {
    LogFilter filter;
    filter.userId = userId;
    filter.action = action;
    filter.limit = limit;
    return search(filter);
}

std::vector<LogEntry> LogService::search(const LogFilter& filter) const {
    return filterEntries(readAll(), filter);
}

std::vector<LogEntry> LogService::loginHistory(const std::string& userId, std::size_t limit) const {
    LogFilter filter;
    filter.userId = userId;
    filter.limit = limit;
    return filterEntries(readEntries(loginLogFile_), filter);
}

bool LogService::clear(std::string& error) {
    std::error_code ec;
    std::filesystem::create_directories(logFile_.parent_path(), ec);
    if (ec) {
        error = "无法创建日志目录：" + ec.message();
        return false;
    }
    std::ofstream out(logFile_, std::ios::binary | std::ios::trunc);
    if (!out) {
        error = "无法清空日志文件";
        return false;
    }
    return true;
}

} // namespace sms
