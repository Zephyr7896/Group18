#pragma once

#include "sms/Models.hpp"
#include "sms/service/LogService.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace sms {

class DataStore;

class AuthService {
public:
    AuthService(DataStore& store, LogService& log);

    std::optional<User> login(const std::string& userId, const std::string& password,
                              std::string& error);
    void logout(const User& user);
    bool changePassword(const std::string& userId, const std::string& oldPassword,
                        const std::string& newPassword, std::string& error);
    std::vector<LogEntry> loginHistory(const std::string& userId, std::size_t limit = 20) const;

    static std::string hashPassword(const std::string& userId, const std::string& password);

private:
    DataStore& store_;
    LogService& log_;
};

} // namespace sms
