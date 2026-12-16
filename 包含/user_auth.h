#ifndef GROUP18_USER_AUTH_H
#define GROUP18_USER_AUTH_H

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace group18 {

enum class Role { Student, Teacher, Admin };

std::string roleCode(Role role);
std::string roleName(Role role);
Role parseRole(const std::string& code);

// accounts.txt 字段：
// 账号|角色|salt|digest|是否启用|学号|连续失败次数|是否锁定
// 第 7、8 字段用于 C1（登录失败 3 次锁定），旧文件只有 6 字段时按 0/false 读取。
struct Account {
    std::string username;
    Role role = Role::Student;
    std::string salt;
    std::string digest;
    bool enabled = true;
    std::string studentId;
    int failedAttempts = 0;
    bool locked = false;
};

struct LoginRecord {
    std::string time;
    std::string username;
    std::string role;
    std::string action;
    std::string detail;
};

struct AuthResult {
    bool ok = false;
    bool locked = false;
    std::string message;
    Role role = Role::Student;
};

class UserAuthService {
public:
    using LogSink = std::function<void(const LoginRecord&)>;
    using LogProvider = std::function<std::vector<LoginRecord>()>;
    using ClassTeacherProvider = std::function<bool(const std::string&, std::string*)>;
    using StudentClassProvider = std::function<bool(const std::string&, std::string*)>;
    using StudentExistsProvider = std::function<bool(const std::string&)>;
    using TeacherRemovedHandler = std::function<void(const std::string&)>;

    explicit UserAuthService(std::string dataDir = "data", bool bootstrapAdmin = true);

    // 接入王斯宁的 LogService / DataStore 时使用；不设置则默认读写 data 目录文本文件。
    void setLogSink(LogSink sink);
    void setLogProvider(LogProvider provider);
    void setClassTeacherProvider(ClassTeacherProvider provider);   // 班级编号 -> 班主任账号
    void setStudentClassProvider(StudentClassProvider provider);   // 学号 -> 班级编号
    void setStudentExistsProvider(StudentExistsProvider provider); // 学号是否存在学生档案
    void setTeacherRemovedHandler(TeacherRemovedHandler handler);  // 删除教师账号时清理班级班主任字段

    bool load(std::string* error = nullptr);
    bool save(std::string* error = nullptr);
    bool ensureBootstrapAdmin(const std::string& username = "admin",
                              const std::string& password = "admin123",
                              std::string* error = nullptr);

    std::map<std::string, Account>& accounts();
    const std::map<std::string, Account>& accounts() const;

    // S1 / T1 / C1
    AuthResult login(const std::string& username, const std::string& password);
    void logout();
    bool isLoggedIn() const;
    const std::string& currentUser() const;
    Role currentRole() const;
    std::string currentRoleName() const;
    bool changePassword(const std::string& oldPassword,
                        const std::string& newPassword,
                        const std::string& repeatPassword,
                        std::string* error = nullptr);
    std::vector<LoginRecord> loginRecords(bool ownOnly) const;

    // A1
    bool addAccount(const std::string& username, Role role,
                    const std::string& initialPassword,
                    const std::string& studentId,
                    std::string* error = nullptr);
    bool removeAccount(const std::string& username, std::string* error = nullptr);
    bool setAccountEnabled(const std::string& username, bool enabled, std::string* error = nullptr);
    bool resetPassword(const std::string& username,
                       const std::string& newPassword,
                       std::string* error = nullptr);
    bool unlockAccount(const std::string& username, std::string* error = nullptr);

    struct BatchResult {
        int ok = 0;
        int failed = 0;
        std::vector<std::string> errors;
    };
    BatchResult importAccountsFromFile(const std::string& path);
    BatchResult batchEnable(const std::vector<std::string>& usernames, bool enabled);
    BatchResult batchRemove(const std::vector<std::string>& usernames);
    BatchResult resetAllPasswords(const std::string& newPassword);

    // A2：服务层二次校验；菜单层也应先调用这些函数。
    bool canManageAccounts() const;
    bool canViewAllLogs() const;
    bool canClearLogs() const;
    bool canAccessClass(const std::string& classId) const;
    bool canAccessStudent(const std::string& studentId) const;

    static std::string makeSalt();
    static std::string digest(const std::string& salt, const std::string& password);

private:
    void log(const std::string& action, const std::string& detail,
             const std::string& usernameOverride = "");

    std::string dataDir_;
    bool bootstrapOnEmpty_;
    std::map<std::string, Account> accounts_;
    std::string currentUser_;
    LogSink logSink_;
    LogProvider logProvider_;
    ClassTeacherProvider classTeacherProvider_;
    StudentClassProvider studentClassProvider_;
    StudentExistsProvider studentExistsProvider_;
    TeacherRemovedHandler teacherRemovedHandler_;
};

// 控制台交互层：直接替换原脚手架中「登录 / 改密 / 登录记录 / 账号管理」菜单即可。
class UserAuthConsole {
public:
    explicit UserAuthConsole(UserAuthService& service) : service_(service) {}

    std::string loginPrompt();        // 成功返回账号，失败返回空串
    void changePasswordPrompt();
    void loginRecordsPrompt();
    void accountManagementPrompt();   // 仅管理员，内部做菜单层拦截

private:
    UserAuthService& service_;
};

} // namespace group18

#endif // GROUP18_USER_AUTH_H
