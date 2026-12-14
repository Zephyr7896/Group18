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

} // namespace

LogService::LogService(std::filesystem::path logFile) : logFile_(std::move(logFile)) {}

bool LogService::log(const std::string& userId, const std::string& role,
                     const std::string& action, const std::string& detail) {
    std::error_code ec;
    std::filesystem::create_directories(logFile_.parent_path(), ec);
    if (ec) return false;

    std::ofstream out(logFile_, std::ios::binary | std::ios::app);
    if (!out) return false;
    out << currentTimestamp() << '|' << sanitizeField(userId) << '|' << sanitizeField(role) << '|'
        << sanitizeField(action) << '|' << sanitizeField(detail) << '\n';
    return static_cast<bool>(out);
}

std::vector<LogEntry> LogService::readAll() const {
    std::vector<LogEntry> entries;
    std::ifstream in(logFile_);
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

std::vector<LogEntry> LogService::query(const std::string& userId, const std::string& action,
                                         std::size_t limit) const {
    std::vector<LogEntry> filtered;
    for (const auto& entry : readAll()) {
        if (!userId.empty() && entry.userId != userId) continue;
        if (!action.empty() && entry.action != action) continue;
        filtered.push_back(entry);
    }

    if (limit > 0 && filtered.size() > limit) {
        filtered.erase(filtered.begin(),
                       filtered.end() - static_cast<std::ptrdiff_t>(limit));
    }
    std::reverse(filtered.begin(), filtered.end());
    return filtered;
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
