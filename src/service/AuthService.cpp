#include "sms/service/AuthService.hpp"

#include "sms/PasswordHasher.hpp"
#include "sms/storage/DataStore.hpp"

namespace sms {

AuthService::AuthService(DataStore& store, LogService& log) : store_(store), log_(log) {}

std::optional<User> AuthService::login(const std::string& userId, const std::string& password,
                                       std::string& error) {
    const User* user = store_.findUser(userId);
    if (!user) {
        log_.log(userId, "unknown", "登录", "失败：账号不存在");
        error = "账号或密码错误";
        return std::nullopt;
    }
    if (!user->enabled()) {
        log_.log(userId, roleToString(user->role()), "登录", "失败：账号已禁用");
        error = "账号已被禁用";
        return std::nullopt;
    }
    if (!verifyPassword(userId, password, user->passwordHash())) {
        log_.log(userId, roleToString(user->role()), "登录", "失败：密码错误");
        error = "账号或密码错误";
        return std::nullopt;
    }

    log_.log(userId, roleToString(user->role()), "登录", "成功");
    return *user;
}

void AuthService::logout(const User& user) {
    log_.log(user.id(), roleToString(user.role()), "退出登录", "成功");
}

bool AuthService::changePassword(const std::string& userId, const std::string& oldPassword,
                                 const std::string& newPassword, std::string& error) {
    User* user = store_.findUser(userId);
    if (!user) {
        error = "账号不存在";
        return false;
    }
    if (!verifyPassword(userId, oldPassword, user->passwordHash())) {
        log_.log(userId, roleToString(user->role()), "修改密码", "失败：原密码错误");
        error = "原密码错误";
        return false;
    }
    if (newPassword.size() < 6) {
        log_.log(userId, roleToString(user->role()), "修改密码", "失败：新密码少于 6 位");
        error = "新密码至少需要 6 位";
        return false;
    }

    const std::string oldHash = user->passwordHash();
    user->setPasswordHash(hashPassword(userId, newPassword));
    std::string saveError;
    if (!store_.save(saveError)) {
        user->setPasswordHash(oldHash);
        log_.log(userId, roleToString(user->role()), "修改密码", "失败：保存数据失败");
        error = "保存密码失败：" + saveError;
        return false;
    }
    log_.log(userId, roleToString(user->role()), "修改密码", "成功");
    return true;
}

std::vector<LogEntry> AuthService::loginHistory(const std::string& userId, std::size_t limit) const {
    return log_.loginHistory(userId, limit);
}

std::string AuthService::hashPassword(const std::string& userId, const std::string& password) {
    return sms::hashPassword(userId, password);
}

} // namespace sms
