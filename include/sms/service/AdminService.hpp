#pragma once

#include "sms/Models.hpp"
#include "sms/service/LogService.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace sms {

class DataStore;

class AdminService {
public:
    AdminService(DataStore& store, LogService& log);

    std::vector<User> listUsers() const;
    std::vector<LogEntry> recentLogs(std::size_t limit = 50) const;
    std::vector<LogEntry> searchLogs(const LogFilter& filter) const;
    bool clearLogs(const std::string& adminId, std::string& error);

private:
    DataStore& store_;
    LogService& log_;
};

} // namespace sms
