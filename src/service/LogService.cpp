/*
 * LogService.cpp —— 日志文件读写与查询的实现
 *
 * 日志文件一行一条记录，字段以 | 分隔：
 *   time|userId|role|action|detail
 *
 * 说明：
 *   - 写入前会清洗字段中的 | 和换行，保证一行始终是 5 列；
 *   - 读取时遇到空行、# 注释行或字段不足 5 列的损坏行会跳过；
 *   - search/query/loginHistory 的结果按“最新记录在前”返回；
 *   - 登录记录单独写入 login_logs.txt，清空操作日志不影响登录记录。
 */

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

// 字段本身不能包含 | 或换行，否则会破坏“一行五列”的日志格式；统一替换成空格。
std::string sanitizeField(std::string text) {
    for (char& ch : text) {
        if (ch == '|' || ch == '\n' || ch == '\r') ch = ' ';
    }
    return text;
}

// 生成当前本地时间，格式与 LogEntry::time 一致。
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

// 按 | 切分一行日志；不做 trim，因为日志字段中的空格可能属于详情文本。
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

// 读取整个日志文件；文件不存在时返回空。
// 单行字段不足 5 列或为空/注释行时跳过，避免一条坏日志影响其它记录。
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

// 调用方只输入日期时，把开始时间补成当天 00:00:00。
std::string normalizeStart(std::string time) {
    if (time.size() == 10) time += " 00:00:00";
    return time;
}

// 调用方只输入日期时，把结束时间补成当天 23:59:59。
std::string normalizeEnd(std::string time) {
    if (time.size() == 10) time += " 23:59:59";
    return time;
}

/*
 * 按 LogFilter 过滤日志。
 *
 * 过滤顺序：
 *   1. 先按账号、身份、操作和时间范围筛选；
 *   2. 如果设置了 limit，保留最后 limit 条（即最新的 limit 条）；
 *   3. 最后 reverse，让返回结果从新到旧排列。
 */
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

// 追加一条记录：先确保父目录存在，再以二进制追加模式写入一行。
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

// 构造函数决定两个日志文件的位置：操作日志用传入路径，登录记录放在同一目录。
LogService::LogService(std::filesystem::path logFile)
    : logFile_(std::move(logFile)),
      loginLogFile_(logFile_.parent_path() / "login_logs.txt") {}

/*
 * 写一条日志。
 * 先把所有字段清洗成不含分隔符/换行的单行文本，再写操作日志；
 * 如果 action 恰好是“登录”，还会写登录记录，供学生查看本人登录历史。
 * 涉及的文件都写成功时才返回 true。
 */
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

// 简单查询：只使用账号和操作两个条件，其余条件保持为空，然后复用 search()。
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

// 登录历史只读 login_logs.txt；该文件只包含“登录”动作，所以这里只按账号和条数过滤。
std::vector<LogEntry> LogService::loginHistory(const std::string& userId, std::size_t limit) const {
    LogFilter filter;
    filter.userId = userId;
    filter.limit = limit;
    return filterEntries(readEntries(loginLogFile_), filter);
}

/*
 * 清空操作日志。
 * 以 trunc 模式打开 logFile_ 即可清空内容；登录记录文件 loginLogFile_ 不会被动到。
 * 失败时通过 error 返回可读原因，成功时返回 true。
 */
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
