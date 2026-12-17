#include "sms/service/AuthService.hpp"

#include "sms/PasswordHasher.hpp"
#include "sms/storage/DataStore.hpp"

namespace sms {
namespace {

bool persistLoginState(DataStore& store, User* user, int previousAttempts, bool previousLocked,
                       std::string& error) {
    if (store.save(error)) return true;
    user->setFailedAttempts(previousAttempts);
    user->setLocked(previousLocked);
    return false;
}

} // namespace

AuthService::AuthService(DataStore& store, LogService& log) : store_(store), log_(log) {}

std::optional<User> AuthService::login(const std::string& userId, const std::string& password,
                                       std::string& error) {
    User* user = store_.findUser(userId);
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
    if (user->locked()) {
        log_.log(userId, roleToString(user->role()), "登录", "失败：账号已锁定");
        error = "账号已锁定，请联系管理员";
        return std::nullopt;
    }
    if (!verifyPassword(userId, password, user->passwordHash())) {
        const int previousAttempts = user->failedAttempts();
        const bool previousLocked = user->locked();
        const int attempts = previousAttempts + 1;
        user->setFailedAttempts(attempts);
        if (attempts >= 3) user->setLocked(true);
        std::string saveError;
        if (!persistLoginState(store_, user, previousAttempts, previousLocked, saveError)) {
            log_.log(userId, roleToString(user->role()), "登录",
                     "失败：密码错误，且登录状态保存失败");
            error = "登录失败：无法保存登录状态：" + saveError;
            return std::nullopt;
        }
        const bool locked = user->locked();
        log_.log(userId, roleToString(user->role()), "登录",
                 locked ? "失败：密码错误，账号已锁定" : "失败：密码错误");
        error = locked ? "账号已锁定，请联系管理员" : "账号或密码错误";
        return std::nullopt;
    }

    if (user->failedAttempts() != 0 || user->locked()) {
        const int previousAttempts = user->failedAttempts();
        const bool previousLocked = user->locked();
        user->setFailedAttempts(0);
        user->setLocked(false);
        std::string saveError;
        if (!persistLoginState(store_, user, previousAttempts, previousLocked, saveError)) {
            log_.log(userId, roleToString(user->role()), "登录",
                     "失败：无法重置连续失败次数");
            error = "登录失败：无法保存登录状态：" + saveError;
            return std::nullopt;
        }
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
