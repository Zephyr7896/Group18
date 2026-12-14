#include "sms/service/AdminService.hpp"

#include "sms/storage/DataStore.hpp"

namespace sms {

AdminService::AdminService(DataStore& store, LogService& log) : store_(store), log_(log) {}

std::vector<User> AdminService::listUsers() const {
    std::vector<User> result;
    for (const auto& [id, user] : store_.users()) result.push_back(user);
    return result;
}

std::vector<LogEntry> AdminService::recentLogs(std::size_t limit) const {
    return log_.query("", "", limit);
}

std::vector<LogEntry> AdminService::searchLogs(const LogFilter& filter) const {
    return log_.search(filter);
}

bool AdminService::clearLogs(const std::string& adminId, std::string& error) {
    if (!log_.clear(error)) return false;
    log_.log(adminId, "admin", "清空日志", "成功");
    return true;
}

} // namespace sms
