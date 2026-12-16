#include "user_auth.h"

#include <cstdio>
#include <fstream>
#include <iostream>
#include <map>
#include <string>

using namespace group18;

namespace {

int failures = 0;

void check(bool condition, const std::string& name) {
    std::cout << (condition ? "[PASS] " : "[FAIL] ") << name << "\n";
    if (!condition) ++failures;
}

void configureProviders(UserAuthService& service) {
    static const std::map<std::string, std::string> studentClass = {
        {"S001", "C01"}, {"S002", "C01"}, {"S003", "C02"}, {"S004", "C02"}
    };
    static const std::map<std::string, std::string> classTeacher = {
        {"C01", "T001"}, {"C02", "T002"}
    };
    service.setStudentClassProvider([](const std::string& id, std::string* out) {
        auto it = studentClass.find(id);
        if (it == studentClass.end()) return false;
        *out = it->second;
        return true;
    });
    service.setClassTeacherProvider([](const std::string& id, std::string* out) {
        auto it = classTeacher.find(id);
        if (it == classTeacher.end()) return false;
        *out = it->second;
        return true;
    });
    service.setStudentExistsProvider([](const std::string& id) {
        return studentClass.count(id) != 0;
    });
}

} // namespace

int main() {
    const std::string dir = "test_auth_data";
    std::remove((dir + "/accounts.txt").c_str());
    std::remove((dir + "/logs.txt").c_str());
    std::remove((dir + "/login_records.txt").c_str());

    UserAuthService service(dir);
    configureProviders(service);

    check(service.accounts().count("admin") == 1, "首次启动创建 admin 账号");
    check(service.login("admin", "admin123").ok, "admin 使用初始密码登录成功");

    std::string error;
    check(service.addAccount("admin2", Role::Admin, "admin222", "", &error), "新增第二个管理员（用于解锁）");
    check(service.addAccount("T001", Role::Teacher, "tea12345", "", &error), "新增教师账号 T001");
    check(service.addAccount("S001", Role::Student, "stu12345", "S001", &error), "新增学生账号 S001（关联档案）");
    check(!service.addAccount("S001", Role::Student, "stu12345", "S001", &error), "重复账号被拒绝");
    check(!service.addAccount("S999", Role::Student, "stu12345", "S999", &error), "未建档学生账号被拒绝");
    service.logout();

    // C1：连续 3 次失败锁定
    AuthResult r = service.login("S001", "bad-one");
    check(!r.ok && !r.locked && service.accounts()["S001"].failedAttempts == 1, "第 1 次错误：失败次数 1，未锁定");
    r = service.login("S001", "bad-two");
    check(!r.ok && !r.locked && service.accounts()["S001"].failedAttempts == 2, "第 2 次错误：失败次数 2，未锁定");
    r = service.login("S001", "bad-three");
    check(!r.ok && r.locked && service.accounts()["S001"].locked, "第 3 次错误：账号被锁定");

    // 重启后锁定状态仍在，且正确密码也无法登录
    UserAuthService restarted(dir);
    configureProviders(restarted);
    check(restarted.accounts()["S001"].locked && restarted.accounts()["S001"].failedAttempts == 3,
          "重启后锁定状态与失败次数保持");
    r = restarted.login("S001", "stu12345");
    check(!r.ok && r.locked, "锁定后正确密码仍被拒绝");

    // 管理员解锁
    check(restarted.login("admin2", "admin222").ok, "第二个管理员登录成功");
    check(restarted.canAccessStudent("S001"), "管理员可访问任意学生档案");
    check(restarted.unlockAccount("S001", &error), "管理员解锁 S001");
    check(!restarted.accounts()["S001"].locked && restarted.accounts()["S001"].failedAttempts == 0,
          "解锁后失败次数清零");
    restarted.logout();

    // 成功登录清零；改密校验
    check(restarted.login("S001", "stu12345").ok, "解锁后使用原密码登录成功");
    check(restarted.accounts()["S001"].failedAttempts == 0, "成功登录后失败次数清零");
    check(!restarted.changePassword("wrong-old", "newpass123", "newpass123", &error), "改密：原密码错误被拒绝");
    check(!restarted.changePassword("stu12345", "newpass123", "mismatch", &error), "改密：两次输入不一致被拒绝");
    check(!restarted.changePassword("stu12345", "123", "123", &error), "改密：新密码过短被拒绝");
    check(restarted.changePassword("stu12345", "newpass123", "newpass123", &error), "改密：合法输入成功");
    restarted.logout();

    // 重启后新密码生效
    UserAuthService afterChange(dir);
    configureProviders(afterChange);
    check(!afterChange.login("S001", "stu12345").ok, "重启后旧密码失效");
    check(afterChange.accounts()["S001"].failedAttempts == 1, "旧密码失败计入次数");
    check(afterChange.login("S001", "newpass123").ok, "重启后新密码登录成功");
    check(afterChange.accounts()["S001"].failedAttempts == 0, "新密码登录清零失败次数");
    afterChange.logout();

    // A2：三类角色权限边界
    check(afterChange.login("T001", "tea12345").ok, "教师 T001 登录成功");
    check(afterChange.canAccessStudent("S001"), "教师可访问本班学生 S001");
    check(!afterChange.canAccessStudent("S003"), "教师访问外班学生 S003 被拒绝");
    check(afterChange.canAccessClass("C01") && !afterChange.canAccessClass("C02"), "教师只能访问本班班级");
    check(!afterChange.canManageAccounts() && !afterChange.canViewAllLogs() && !afterChange.canClearLogs(),
          "教师不能管理账号或查看/清空全局日志");
    afterChange.logout();

    check(afterChange.login("S001", "newpass123").ok, "学生 S001 登录成功");
    check(afterChange.canAccessStudent("S001") && !afterChange.canAccessStudent("S002"),
          "学生只能访问本人档案");
    check(!afterChange.canManageAccounts() && !afterChange.canAccessClass("C02"), "学生越权访问被拒绝");
    const auto ownRecords = afterChange.loginRecords(false);
    bool onlyOwn = true;
    for (const auto& record : ownRecords) if (record.username != "S001") onlyOwn = false;
    check(onlyOwn && !ownRecords.empty(), "学生强制只能查看本人登录记录");
    afterChange.logout();

    // A1：禁用 / 重置 / 删除立即生效且重启后保持
    check(afterChange.login("admin2", "admin222").ok, "管理员登录执行账号管理");
    check(afterChange.addAccount("S002", Role::Student, "stu21234", "S002", &error), "新增学生账号 S002");
    check(afterChange.setAccountEnabled("S002", false, &error), "禁用 S002");
    check(afterChange.resetPassword("S002", "reset123", &error), "重置 S002 密码并清除锁定");
    check(afterChange.setAccountEnabled("S002", true, &error), "重新启用 S002");
    check(afterChange.removeAccount("S002", &error), "删除 S002 账号");
    afterChange.logout();

    UserAuthService verify(dir);
    configureProviders(verify);
    check(!verify.login("S002", "reset123").ok, "重启后被删除账号无法登录");

    // 批量导入：合法 2 行，非法 2 行
    check(verify.login("admin2", "admin222").ok, "管理员登录执行批量导入");
    const std::string importFile = "test_accounts_import.txt";
    {
        std::ofstream out(importFile.c_str(), std::ios::binary);
        out << "# 账号|student或teacher|初始密码|学生学号\n"
            << "T002|teacher|tea21234|\n"
            << "S003|student|stu31234|S003\n"
            << "BAD|student|short|S004\n"
            << "S001|student|dup12345|S001\n";
    }
    const auto batch = verify.importAccountsFromFile(importFile);
    check(batch.ok == 2 && batch.failed == 2, "批量导入：成功 2 行、拒绝 2 行并给出行号");
    verify.logout();

    std::cout << "\n总计失败项：" << failures << "\n";
    return failures == 0 ? 0 : 1;
}
