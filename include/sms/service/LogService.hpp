#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace sms {

/*
 * 日志模块接口。
 *
 * 每行日志格式：time|userId|role|action|detail
 * 具体读写实现见 src/service/LogService.cpp。
 *
 * 日志分成两个文件：
 *   logs.txt        操作日志（登录、改密、成绩修改、导入导出、备份恢复等）；
 *   login_logs.txt  登录记录，由 LogService 自动放在操作日志的同一目录。
 * 清空操作日志不会删除登录记录，学生仍可查看自己的登录历史。
 */

// 一条日志记录，对应日志文件中的一行。
struct LogEntry {
    std::string time;    // 记录时间，格式 YYYY-MM-DD HH:MM:SS
    std::string userId;  // 操作账号
    std::string role;    // 身份：通常为 student / teacher / admin
    std::string action;  // 操作名称，例如“登录”“修改密码”“批量导入成绩”
    std::string detail;  // 操作详情
};

// 日志查询条件；空字符串表示该字段不限制。
struct LogFilter {
    std::string userId;      // 账号
    std::string role;        // 身份编码
    std::string action;      // 操作名称
    std::string startTime;   // 开始时间，可只写日期
    std::string endTime;     // 结束时间，可只写日期
    std::size_t limit = 0;   // 0 表示不限条数；大于 0 时只保留最近 limit 条
};

/*
 * 日志服务。
 * query/search/loginHistory 的结果按“最新记录在前”排列；readAll 保持文件原始顺序。
 */
class LogService {
public:
    // logFile 通常是 data/logs.txt；登录记录路径自动推导为同一目录下的 login_logs.txt。
    explicit LogService(std::filesystem::path logFile);

    // 追加一条日志；action 恰好为“登录”时同时写入登录记录。
    // 返回 false 表示至少一个文件写入失败。
    bool log(const std::string& userId, const std::string& role,
             const std::string& action, const std::string& detail);

    // 按文件原始顺序读取全部操作日志（旧记录在前）。
    std::vector<LogEntry> readAll() const;

    // 按账号和操作做简单查询；limit=0 表示不限条数，结果最新在前。
    std::vector<LogEntry> query(const std::string& userId = "", const std::string& action = "",
                                std::size_t limit = 0) const;

    // 按 LogFilter 的多条件组合查询，结果最新在前。
    std::vector<LogEntry> search(const LogFilter& filter) const;

    // 登录记录单独保存在 login_logs.txt，清空操作日志不会删除它。
    // 只读取该账号的登录记录，结果最新在前。
    std::vector<LogEntry> loginHistory(const std::string& userId, std::size_t limit = 0) const;

    // 只清空操作日志 logFile_，不删除 login_logs.txt。
    bool clear(std::string& error);

    // 操作日志和登录记录的文件路径。
    const std::filesystem::path& logFile() const noexcept { return logFile_; }
    const std::filesystem::path& loginLogFile() const noexcept { return loginLogFile_; }

private:
    std::filesystem::path logFile_;       // 操作日志路径
    std::filesystem::path loginLogFile_;  // 登录记录路径
};

} // namespace sms
