#include "sms/service/AdminService.hpp"

#include "sms/PasswordHasher.hpp"
#include "sms/storage/DataStore.hpp"

#include <algorithm>
#include <utility>

namespace sms {
namespace {

const User* activeAdmin(const DataStore& store, const std::string& adminId) {
    const User* user = store.findUser(adminId);
    if (!user || user->role() != Role::Admin || !user->enabled() || user->locked()) return nullptr;
    return user;
}

int enabledAdminCount(const DataStore& store) {
    int count = 0;
    for (const auto& [id, user] : store.users()) {
        if (user.role() == Role::Admin && user.enabled()) ++count;
    }
    return count;
}

} // namespace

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
    if (!activeAdmin(store_, adminId)) {
        error = "只有管理员可以清空操作日志";
        return false;
    }
    if (!log_.clear(error)) return false;
    log_.log(adminId, "admin", "清空日志", "成功");
    return true;
}

bool AdminService::addAccount(const std::string& adminId, const std::string& username, Role role,
                              const std::string& password, std::string& error) {
    if (!activeAdmin(store_, adminId)) {
        error = "只有管理员可以新增账号";
        return false;
    }
    if (username.empty()) {
        error = "账号不能为空";
        return false;
    }
    if (store_.findUser(username)) {
        error = "账号已存在";
        return false;
    }
    if (password.size() < 6) {
        error = "密码至少需要 6 位";
        return false;
    }

    std::string displayName = username;
    if (role == Role::Student) {
        const Student* student = store_.findStudent(username);
        if (!student) {
            error = "请先创建该学生档案";
            return false;
        }
        displayName = student->name();
    } else if (role == Role::Teacher) {
        const Teacher* teacher = store_.findTeacher(username);
        if (!teacher) {
            error = "请先创建该教师档案";
            return false;
        }
        displayName = teacher->name();
    }

    store_.users().emplace(username, User(username, hashPassword(username, password), displayName,
                                          role, true));
    std::string saveError;
    if (!store_.save(saveError)) {
        store_.users().erase(username);
        error = "保存账号失败：" + saveError;
        return false;
    }
    log_.log(adminId, "admin", "新增账号", username + " " + roleToString(role));
    return true;
}

bool AdminService::removeAccount(const std::string& adminId, const std::string& username,
                                 std::string& error) {
    if (!activeAdmin(store_, adminId)) {
        error = "只有管理员可以删除账号";
        return false;
    }
    User* target = store_.findUser(username);
    if (!target) {
        error = "账号不存在";
        return false;
    }
    if (username == adminId) {
        error = "不能删除当前登录账号";
        return false;
    }
    if (target->role() == Role::Admin && target->enabled() && enabledAdminCount(store_) <= 1) {
        error = "不能删除最后一个启用的管理员账号";
        return false;
    }
    const auto oldUsers = store_.users();
    const auto oldStudents = store_.students();
    const auto oldTeachers = store_.teachers();
    const auto oldClasses = store_.classes();
    const auto oldGrades = store_.grades();
    const Role role = target->role();

    store_.users().erase(username);
    if (role == Role::Student) {
        store_.students().erase(username);
        auto& grades = store_.grades();
        grades.erase(std::remove_if(grades.begin(), grades.end(),
                                    [&username](const GradeRecord& grade) {
                                        return grade.studentId == username;
                                    }),
                     grades.end());
    } else if (role == Role::Teacher) {
        for (auto& [id, item] : store_.classes()) {
            if (item.headTeacherId == username) item.headTeacherId.clear();
        }
        store_.teachers().erase(username);
    }

    std::string saveError;
    if (!store_.save(saveError)) {
        store_.users() = oldUsers;
        store_.students() = oldStudents;
        store_.teachers() = oldTeachers;
        store_.classes() = oldClasses;
        store_.grades() = oldGrades;
        error = "保存账号删除结果失败：" + saveError;
        return false;
    }
    log_.log(adminId, "admin", "删除账号", username);
    return true;
}

bool AdminService::setAccountEnabled(const std::string& adminId, const std::string& username,
                                     bool enabled, std::string& error) {
    if (!activeAdmin(store_, adminId)) {
        error = "只有管理员可以启用或禁用账号";
        return false;
    }
    User* target = store_.findUser(username);
    if (!target) {
        error = "账号不存在";
        return false;
    }
    if (!enabled && username == adminId) {
        error = "不能禁用当前登录账号";
        return false;
    }
    if (!enabled && target->role() == Role::Admin && target->enabled()
        && enabledAdminCount(store_) <= 1) {
        error = "不能禁用最后一个启用的管理员账号";
        return false;
    }
    const bool previous = target->enabled();
    target->setEnabled(enabled);
    std::string saveError;
    if (!store_.save(saveError)) {
        target->setEnabled(previous);
        error = "保存账号状态失败：" + saveError;
        return false;
    }
    log_.log(adminId, "admin", enabled ? "启用账号" : "禁用账号", username);
    return true;
}

bool AdminService::resetPassword(const std::string& adminId, const std::string& username,
                                 const std::string& newPassword, std::string& error) {
    if (!activeAdmin(store_, adminId)) {
        error = "只有管理员可以重置密码";
        return false;
    }
    User* target = store_.findUser(username);
    if (!target) {
        error = "账号不存在";
        return false;
    }
    if (newPassword.size() < 6) {
        error = "密码至少需要 6 位";
        return false;
    }
    const std::string previousHash = target->passwordHash();
    const int previousAttempts = target->failedAttempts();
    const bool previousLocked = target->locked();
    target->setPasswordHash(hashPassword(username, newPassword));
    target->setFailedAttempts(0);
    target->setLocked(false);
    std::string saveError;
    if (!store_.save(saveError)) {
        target->setPasswordHash(previousHash);
        target->setFailedAttempts(previousAttempts);
        target->setLocked(previousLocked);
        error = "保存密码失败：" + saveError;
        return false;
    }
    log_.log(adminId, "admin", "重置密码", username);
    return true;
}

bool AdminService::unlockAccount(const std::string& adminId, const std::string& username,
                                 std::string& error) {
    if (!activeAdmin(store_, adminId)) {
        error = "只有管理员可以解锁账号";
        return false;
    }
    User* target = store_.findUser(username);
    if (!target) {
        error = "账号不存在";
        return false;
    }
    const int previousAttempts = target->failedAttempts();
    const bool previousLocked = target->locked();
    target->setFailedAttempts(0);
    target->setLocked(false);
    std::string saveError;
    if (!store_.save(saveError)) {
        target->setFailedAttempts(previousAttempts);
        target->setLocked(previousLocked);
        error = "保存解锁状态失败：" + saveError;
        return false;
    }
    log_.log(adminId, "admin", "解锁账号", username);
    return true;
}

} // namespace sms
