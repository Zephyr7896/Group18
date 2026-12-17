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
    bool addAccount(const std::string& adminId, const std::string& username, Role role,
                    const std::string& password, std::string& error);
    bool removeAccount(const std::string& adminId, const std::string& username, std::string& error);
    bool setAccountEnabled(const std::string& adminId, const std::string& username, bool enabled,
                           std::string& error);
    bool resetPassword(const std::string& adminId, const std::string& username,
                       const std::string& newPassword, std::string& error);
    bool unlockAccount(const std::string& adminId, const std::string& username,
                       std::string& error);

private:
    DataStore& store_;
    LogService& log_;
};

} // namespace sms
