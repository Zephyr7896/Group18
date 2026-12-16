#include "user_auth.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <random>
#include <sstream>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <direct.h>
#include <windows.h>
#else
#include <sys/stat.h>
#endif

namespace group18 {
namespace {

std::string trim(const std::string& value) {
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    const auto last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1);
}

std::string ask(const std::string& prompt) {
    std::cout << prompt;
    std::string value;
    std::getline(std::cin, value);
    return trim(value);
}

int readInt(const std::string& prompt, int low, int high) {
    for (;;) {
        const std::string value = ask(prompt);
        try {
            std::size_t used = 0;
            const long result = std::stol(value, &used);
            if (used == value.size() && result >= low && result <= high)
                return static_cast<int>(result);
        } catch (...) {}
        std::cout << "输入无效，请输入 " << low << " 到 " << high << " 之间的整数。\n";
    }
}

bool confirm(const std::string& prompt) {
    for (;;) {
        const std::string value = ask(prompt + "（y/n）：");
        if (value == "y" || value == "Y") return true;
        if (value == "n" || value == "N") return false;
        std::cout << "请输入 y 或 n。\n";
    }
}

std::string nowText() {
    const std::time_t now = std::time(nullptr);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    std::ostringstream out;
    out << std::put_time(&local, "%Y-%m-%d %H:%M:%S");
    return out.str();
}

std::string encode(const std::string& value) {
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : value) {
        if (c == '%' || c == '|' || c == '\n' || c == '\r') {
            out.push_back('%');
            out.push_back(hex[c >> 4]);
            out.push_back(hex[c & 15]);
        } else {
            out.push_back(static_cast<char>(c));
        }
    }
    return out;
}

int hexValue(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

std::string decode(const std::string& value) {
    std::string out;
    for (std::size_t i = 0; i < value.size(); ++i) {
        if (value[i] == '%' && i + 2 < value.size()) {
            const int a = hexValue(value[i + 1]), b = hexValue(value[i + 2]);
            if (a >= 0 && b >= 0) {
                out.push_back(static_cast<char>((a << 4) | b));
                i += 2;
                continue;
            }
        }
        out.push_back(value[i]);
    }
    return out;
}

std::vector<std::string> split(const std::string& line, char separator = '|') {
    std::vector<std::string> fields;
    std::string field;
    std::istringstream in(line);
    while (std::getline(in, field, separator)) fields.push_back(field);
    if (!line.empty() && line.back() == separator) fields.emplace_back();
    return fields;
}

bool createDirectories(const std::string& path) {
    if (path.empty()) return false;
    std::string value = path;
    for (char& c : value) if (c == '\\') c = '/';
    std::string current;
    std::size_t start = 0;
#ifdef _WIN32
    if (value.size() >= 2 && value[1] == ':') { current = value.substr(0, 2); start = 2; }
#endif
    if (!value.empty() && value[0] == '/') { current = "/"; start = 1; }
    while (start <= value.size()) {
        const std::size_t end = value.find('/', start);
        const std::string part = value.substr(start, end == std::string::npos ? std::string::npos : end - start);
        if (!part.empty() && part != ".") {
            if (!current.empty() && current != "/") current += "/";
            current += part;
#ifdef _WIN32
            if (_mkdir(current.c_str()) != 0 && errno != EEXIST) return false;
#else
            if (mkdir(current.c_str(), 0755) != 0 && errno != EEXIST) return false;
#endif
        }
        if (end == std::string::npos) break;
        start = end + 1;
    }
#ifdef _WIN32
    struct _stat info;
    return _stat(path.c_str(), &info) == 0 && (info.st_mode & _S_IFDIR) != 0;
#else
    struct stat info;
    return stat(path.c_str(), &info) == 0 && S_ISDIR(info.st_mode);
#endif
}

std::string joinPath(const std::string& dir, const std::string& file) {
    if (dir.empty() || dir == ".") return file;
    if (dir.back() == '/' || dir.back() == '\\') return dir + file;
    return dir + "/" + file;
}

std::vector<std::vector<std::string>> readLines(const std::string& file) {
    std::vector<std::vector<std::string>> rows;
    std::ifstream in(file.c_str(), std::ios::binary);
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty()) continue;
        auto fields = split(line);
        for (auto& field : fields) field = decode(field);
        rows.push_back(std::move(fields));
    }
    return rows;
}

bool writeLines(const std::string& file, const std::vector<std::vector<std::string>>& rows) {
    createDirectories(file.substr(0, file.find_last_of("/\\")));
    std::ofstream out(file.c_str(), std::ios::binary | std::ios::trunc);
    if (!out) return false;
    for (const auto& row : rows) {
        for (std::size_t i = 0; i < row.size(); ++i) {
            if (i) out << '|';
            out << encode(row[i]);
        }
        out << '\n';
    }
    return static_cast<bool>(out);
}

// 与脚手架保持一致的无第三方库 SHA-256 实现。
std::string sha256(const std::string& input) {
    static const uint32_t k[64] = {
        0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
        0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
        0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
        0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
        0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
        0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
        0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
        0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
    };
    std::vector<uint8_t> data(input.begin(), input.end());
    const uint64_t bitLength = static_cast<uint64_t>(data.size()) * 8;
    data.push_back(0x80);
    while (data.size() % 64 != 56) data.push_back(0);
    for (int i = 7; i >= 0; --i) data.push_back(static_cast<uint8_t>(bitLength >> (i * 8)));
    uint32_t h[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    for (std::size_t block = 0; block < data.size(); block += 64) {
        uint32_t w[64]{};
        for (int i = 0; i < 16; ++i) {
            const std::size_t p = block + static_cast<std::size_t>(i) * 4;
            w[i] = (static_cast<uint32_t>(data[p]) << 24) | (static_cast<uint32_t>(data[p+1]) << 16) |
                   (static_cast<uint32_t>(data[p+2]) << 8) | data[p+3];
        }
        for (int i = 16; i < 64; ++i) {
            const uint32_t s0 = ((w[i-15] >> 7) | (w[i-15] << 25)) ^ ((w[i-15] >> 18) | (w[i-15] << 14)) ^ (w[i-15] >> 3);
            const uint32_t s1 = ((w[i-2] >> 17) | (w[i-2] << 15)) ^ ((w[i-2] >> 19) | (w[i-2] << 13)) ^ (w[i-2] >> 10);
            w[i] = w[i-16] + s0 + w[i-7] + s1;
        }
        uint32_t a=h[0],b=h[1],c=h[2],d=h[3],e=h[4],f=h[5],g=h[6],hh=h[7];
        for (int i = 0; i < 64; ++i) {
            const uint32_t s1=((e>>6)|(e<<26))^((e>>11)|(e<<21))^((e>>25)|(e<<7));
            const uint32_t ch=(e&f)^((~e)&g);
            const uint32_t t1=hh+s1+ch+k[i]+w[i];
            const uint32_t s0=((a>>2)|(a<<30))^((a>>13)|(a<<19))^((a>>22)|(a<<10));
            const uint32_t maj=(a&b)^(a&c)^(b&c);
            const uint32_t t2=s0+maj;
            hh=g; g=f; f=e; e=d+t1; d=c; c=b; b=a; a=t1+t2;
        }
        h[0]+=a;h[1]+=b;h[2]+=c;h[3]+=d;h[4]+=e;h[5]+=f;h[6]+=g;h[7]+=hh;
    }
    std::ostringstream out;
    out << std::hex << std::setfill('0');
    for (uint32_t value : h) out << std::setw(8) << value;
    return out.str();
}

std::vector<std::string> splitNames(const std::string& input) {
    std::vector<std::string> names;
    std::istringstream stream(input);
    std::string name;
    while (std::getline(stream, name, ',')) {
        name = trim(name);
        if (!name.empty()) names.push_back(name);
    }
    return names;
}

} // namespace

std::string roleCode(Role role) {
    if (role == Role::Student) return "student";
    if (role == Role::Teacher) return "teacher";
    return "admin";
}

std::string roleName(Role role) {
    if (role == Role::Student) return "学生";
    if (role == Role::Teacher) return "教师";
    return "超级管理员";
}

Role parseRole(const std::string& code) {
    if (code == "student") return Role::Student;
    if (code == "teacher") return Role::Teacher;
    return Role::Admin;
}

UserAuthService::UserAuthService(std::string dataDir, bool bootstrapAdmin)
    : dataDir_(std::move(dataDir)), bootstrapOnEmpty_(bootstrapAdmin) {
    load(nullptr);
}

void UserAuthService::setLogSink(LogSink sink) { logSink_ = std::move(sink); }
void UserAuthService::setLogProvider(LogProvider provider) { logProvider_ = std::move(provider); }
void UserAuthService::setClassTeacherProvider(ClassTeacherProvider provider) { classTeacherProvider_ = std::move(provider); }
void UserAuthService::setStudentClassProvider(StudentClassProvider provider) { studentClassProvider_ = std::move(provider); }
void UserAuthService::setStudentExistsProvider(StudentExistsProvider provider) { studentExistsProvider_ = std::move(provider); }
void UserAuthService::setTeacherRemovedHandler(TeacherRemovedHandler handler) { teacherRemovedHandler_ = std::move(handler); }

bool UserAuthService::load(std::string* error) {
    createDirectories(dataDir_);
    accounts_.clear();
    const auto rows = readLines(joinPath(dataDir_, "accounts.txt"));
    for (const auto& r : rows) {
        if (r.size() < 6) continue;
        if (r[1] != "student" && r[1] != "teacher" && r[1] != "admin") continue;
        Account a;
        a.username = r[0];
        a.role = parseRole(r[1]);
        a.salt = r[2];
        a.digest = r[3];
        a.enabled = r[4] != "0";
        a.studentId = r[5];
        if (r.size() >= 7) {
            try { a.failedAttempts = std::max(0, std::stoi(r[6])); } catch (...) { a.failedAttempts = 0; }
        }
        if (r.size() >= 8) a.locked = r[7] == "1";
        // 失败次数已满但没写锁定标记时，也视为锁定，避免绕过。
        if (a.failedAttempts >= 3) a.locked = true;
        accounts_[a.username] = a;
    }
    if (accounts_.empty() && bootstrapOnEmpty_ && !ensureBootstrapAdmin("admin", "admin123", error)) return false;
    return true;
}

bool UserAuthService::save(std::string* error) {
    std::vector<std::vector<std::string>> rows;
    for (const auto& item : accounts_) {
        const Account& a = item.second;
        rows.push_back({a.username, roleCode(a.role), a.salt, a.digest,
                        a.enabled ? "1" : "0", a.studentId,
                        std::to_string(a.failedAttempts), a.locked ? "1" : "0"});
    }
    if (!writeLines(joinPath(dataDir_, "accounts.txt"), rows)) {
        if (error) *error = "账号数据写入失败：" + joinPath(dataDir_, "accounts.txt");
        return false;
    }
    return true;
}

bool UserAuthService::ensureBootstrapAdmin(const std::string& username,
                                           const std::string& password,
                                           std::string* error) {
    if (!accounts_.empty()) return true;
    if (password.size() < 6) {
        if (error) *error = "初始管理员密码至少需要 6 位";
        return false;
    }
    Account a;
    a.username = username;
    a.role = Role::Admin;
    a.salt = makeSalt();
    a.digest = digest(a.salt, password);
    accounts_[username] = a;
    if (!save(error)) return false;
    log("系统初始化", "创建初始管理员 admin，请登录后立即修改密码", username);
    return true;
}

std::map<std::string, Account>& UserAuthService::accounts() { return accounts_; }
const std::map<std::string, Account>& UserAuthService::accounts() const { return accounts_; }

void UserAuthService::log(const std::string& action, const std::string& detail,
                          const std::string& usernameOverride) {
    LoginRecord record;
    record.time = nowText();
    record.username = usernameOverride.empty() ? currentUser_ : usernameOverride;
    if (record.username.empty()) record.username = "未登录";
    record.role = currentUser_.empty() ? "未登录" : currentRoleName();
    record.action = action;
    record.detail = detail;

    if (logSink_) {
        logSink_(record);
    } else {
        const std::string file = joinPath(dataDir_, "logs.txt");
        auto rows = readLines(file);
        rows.push_back({record.time, record.username, record.role, record.action, record.detail});
        writeLines(file, rows);
    }

    // 登录记录单独保存，避免管理员清空操作日志后学生查不到自己的登录历史。
    if (action == "登录成功" || action == "登录失败") {
        const std::string file = joinPath(dataDir_, "login_records.txt");
        auto rows = readLines(file);
        rows.push_back({record.time, record.username, record.role, record.action, record.detail});
        writeLines(file, rows);
    }
}

std::string UserAuthService::makeSalt() {
    std::random_device rd;
    std::mt19937_64 gen(rd());
    std::uniform_int_distribution<uint64_t> dist;
    std::ostringstream out;
    out << std::hex << dist(gen) << dist(gen);
    return out.str();
}

std::string UserAuthService::digest(const std::string& salt, const std::string& password) {
    return sha256(salt + ":" + password);
}

AuthResult UserAuthService::login(const std::string& username, const std::string& password) {
    AuthResult result;
    auto it = accounts_.find(username);
    if (it == accounts_.end()) {
        log("登录失败", username + "（账号不存在）", username);
        result.message = "账号或密码错误。";
        return result;
    }
    Account& a = it->second;
    if (!a.enabled) {
        log("登录失败", username + "（账号已禁用）", username);
        result.message = "账号已禁用，请联系管理员。";
        return result;
    }
    if (a.locked) {
        log("登录失败", username + "（账号已锁定）", username);
        result.locked = true;
        result.message = "账号已锁定，请联系管理员解锁或重置密码。";
        return result;
    }
    if (digest(a.salt, password) != a.digest) {
        ++a.failedAttempts;
        const bool nowLocked = a.failedAttempts >= 3;
        if (nowLocked) a.locked = true;
        save(nullptr);
        log("登录失败", username + "（第 " + std::to_string(a.failedAttempts) + " 次密码错误" +
                       (nowLocked ? "，账号已锁定" : "") + "）", username);
        result.locked = nowLocked;
        result.message = nowLocked
            ? "连续 3 次密码错误，账号已锁定，请联系管理员。"
            : "密码错误，你还有 " + std::to_string(3 - a.failedAttempts) + " 次机会。";
        return result;
    }

    const bool needSave = a.failedAttempts != 0 || a.locked;
    a.failedAttempts = 0;
    a.locked = false;
    if (needSave) save(nullptr);
    currentUser_ = username;
    log("登录成功", roleName(a.role));
    result.ok = true;
    result.role = a.role;
    result.message = "登录成功，欢迎，" + username + "（" + roleName(a.role) + "）。";
    return result;
}

void UserAuthService::logout() {
    if (!isLoggedIn()) return;
    log("退出登录", "");
    currentUser_.clear();
}

bool UserAuthService::isLoggedIn() const { return !currentUser_.empty(); }
const std::string& UserAuthService::currentUser() const { return currentUser_; }

Role UserAuthService::currentRole() const {
    auto it = accounts_.find(currentUser_);
    return it == accounts_.end() ? Role::Student : it->second.role;
}

std::string UserAuthService::currentRoleName() const {
    return currentUser_.empty() ? "未登录" : roleName(currentRole());
}

bool UserAuthService::changePassword(const std::string& oldPassword,
                                     const std::string& newPassword,
                                     const std::string& repeatPassword,
                                     std::string* error) {
    auto it = accounts_.find(currentUser_);
    if (it == accounts_.end()) {
        if (error) *error = "请先登录。";
        return false;
    }
    Account& a = it->second;
    if (digest(a.salt, oldPassword) != a.digest) {
        log("修改密码失败", "原密码错误");
        if (error) *error = "当前密码不正确。";
        return false;
    }
    if (newPassword.size() < 6) {
        if (error) *error = "新密码至少需要 6 位。";
        return false;
    }
    if (newPassword != repeatPassword) {
        if (error) *error = "两次输入的新密码不一致。";
        return false;
    }
    a.salt = makeSalt();
    a.digest = digest(a.salt, newPassword);
    a.failedAttempts = 0;
    a.locked = false;
    if (!save(error)) return false;
    log("修改密码", "成功");
    return true;
}

std::vector<LoginRecord> UserAuthService::loginRecords(bool ownOnly) const {
    std::vector<LoginRecord> records;
    if (!isLoggedIn()) return records;
    if (currentRole() == Role::Student) ownOnly = true; // 学生强制只能看本人记录

    if (logProvider_) {
        records = logProvider_();
    } else {
        std::string file = joinPath(dataDir_, "login_records.txt");
        auto rows = readLines(file);
        if (rows.empty()) {
            file = joinPath(dataDir_, "logs.txt");
            rows = readLines(file);
        }
        for (const auto& r : rows) {
            if (r.size() < 5) continue;
            if (r[3] != "登录成功" && r[3] != "登录失败") continue;
            records.push_back({r[0], r[1], r[2], r[3], r[4]});
        }
    }

    std::vector<LoginRecord> result;
    for (const auto& record : records) {
        if (ownOnly && record.username != currentUser_) continue;
        result.push_back(record);
    }
    return result;
}

bool UserAuthService::canManageAccounts() const { return isLoggedIn() && currentRole() == Role::Admin; }
bool UserAuthService::canViewAllLogs() const { return isLoggedIn() && currentRole() == Role::Admin; }
bool UserAuthService::canClearLogs() const { return isLoggedIn() && currentRole() == Role::Admin; }

bool UserAuthService::canAccessClass(const std::string& classId) const {
    if (!isLoggedIn()) return false;
    const Role role = currentRole();
    if (role == Role::Admin) return true;
    if (role == Role::Student) {
        auto it = accounts_.find(currentUser_);
        if (it == accounts_.end() || it->second.studentId.empty() || !studentClassProvider_) return false;
        std::string ownClass;
        return studentClassProvider_(it->second.studentId, &ownClass) && ownClass == classId;
    }
    if (role == Role::Teacher) {
        std::string teacher;
        return classTeacherProvider_ && classTeacherProvider_(classId, &teacher) && teacher == currentUser_;
    }
    return false;
}

bool UserAuthService::canAccessStudent(const std::string& studentId) const {
    if (!isLoggedIn()) return false;
    const Role role = currentRole();
    if (role == Role::Admin) return true;
    if (role == Role::Student) {
        auto it = accounts_.find(currentUser_);
        return it != accounts_.end() && it->second.studentId == studentId;
    }
    if (role == Role::Teacher) {
        std::string classId;
        if (!studentClassProvider_ || !studentClassProvider_(studentId, &classId)) return false;
        return canAccessClass(classId);
    }
    return false;
}

bool UserAuthService::addAccount(const std::string& username, Role role,
                                 const std::string& initialPassword,
                                 const std::string& studentId,
                                 std::string* error) {
    if (!canManageAccounts()) {
        if (error) *error = "无权限：只有管理员可以管理账号。";
        return false;
    }
    if (username.empty() || accounts_.count(username)) {
        if (error) *error = "账号不能为空或已存在。";
        return false;
    }
    if (initialPassword.size() < 6) {
        if (error) *error = "初始密码至少需要 6 位。";
        return false;
    }
    if (role == Role::Student) {
        if (studentId.empty()) {
            if (error) *error = "学生账号必须关联学号，请先创建学生档案。";
            return false;
        }
        if (!studentExistsProvider_ || !studentExistsProvider_(studentId)) {
            if (error) *error = "学生档案不存在，请先由管理员/教师创建学生档案。";
            return false;
        }
        for (const auto& item : accounts_) {
            if (item.second.role == Role::Student && item.second.studentId == studentId) {
                if (error) *error = "该学生已有登录账号。";
                return false;
            }
        }
    }
    Account a;
    a.username = username;
    a.role = role;
    a.salt = makeSalt();
    a.digest = digest(a.salt, initialPassword);
    a.studentId = role == Role::Student ? studentId : "";
    accounts_[username] = a;
    if (!save(error)) return false;
    log("新增账号", username + "（" + roleName(role) + "）");
    return true;
}

bool UserAuthService::removeAccount(const std::string& username, std::string* error) {
    if (!canManageAccounts()) {
        if (error) *error = "无权限：只有管理员可以管理账号。";
        return false;
    }
    auto it = accounts_.find(username);
    if (it == accounts_.end()) {
        if (error) *error = "未找到该账号。";
        return false;
    }
    if (username == currentUser_) {
        if (error) *error = "不能删除当前登录账号。";
        return false;
    }
    if (it->second.role == Role::Admin && it->second.enabled) {
        std::size_t admins = 0;
        for (const auto& item : accounts_)
            if (item.second.role == Role::Admin && item.second.enabled) ++admins;
        if (admins <= 1) {
            if (error) *error = "不能删除最后一个启用的管理员账号。";
            return false;
        }
    }
    const Role removedRole = it->second.role;
    accounts_.erase(it);
    if (removedRole == Role::Teacher && teacherRemovedHandler_) teacherRemovedHandler_(username);
    if (!save(error)) return false;
    log("删除账号", username);
    return true;
}

bool UserAuthService::setAccountEnabled(const std::string& username, bool enabled, std::string* error) {
    if (!canManageAccounts()) {
        if (error) *error = "无权限：只有管理员可以管理账号。";
        return false;
    }
    auto it = accounts_.find(username);
    if (it == accounts_.end()) {
        if (error) *error = "未找到该账号。";
        return false;
    }
    if (!enabled && username == currentUser_) {
        if (error) *error = "不能禁用当前登录账号。";
        return false;
    }
    if (!enabled && it->second.role == Role::Admin && it->second.enabled) {
        std::size_t admins = 0;
        for (const auto& item : accounts_)
            if (item.second.role == Role::Admin && item.second.enabled) ++admins;
        if (admins <= 1) {
            if (error) *error = "不能禁用最后一个启用的管理员账号。";
            return false;
        }
    }
    it->second.enabled = enabled;
    if (!save(error)) return false;
    log(enabled ? "启用账号" : "禁用账号", username);
    return true;
}

bool UserAuthService::resetPassword(const std::string& username,
                                    const std::string& newPassword,
                                    std::string* error) {
    if (!canManageAccounts()) {
        if (error) *error = "无权限：只有管理员可以管理账号。";
        return false;
    }
    auto it = accounts_.find(username);
    if (it == accounts_.end()) {
        if (error) *error = "未找到该账号。";
        return false;
    }
    if (newPassword.size() < 6) {
        if (error) *error = "新密码至少需要 6 位。";
        return false;
    }
    it->second.salt = makeSalt();
    it->second.digest = digest(it->second.salt, newPassword);
    it->second.failedAttempts = 0;
    it->second.locked = false;
    if (!save(error)) return false;
    log("重置密码", username);
    return true;
}

bool UserAuthService::unlockAccount(const std::string& username, std::string* error) {
    if (!canManageAccounts()) {
        if (error) *error = "无权限：只有管理员可以管理账号。";
        return false;
    }
    auto it = accounts_.find(username);
    if (it == accounts_.end()) {
        if (error) *error = "未找到该账号。";
        return false;
    }
    it->second.locked = false;
    it->second.failedAttempts = 0;
    if (!save(error)) return false;
    log("解锁账号", username);
    return true;
}

UserAuthService::BatchResult UserAuthService::importAccountsFromFile(const std::string& path) {
    BatchResult result;
    if (!canManageAccounts()) {
        result.errors.push_back("无权限：只有管理员可以批量导入账号。");
        return result;
    }
    std::ifstream in(path.c_str(), std::ios::binary);
    if (!in) {
        result.errors.push_back("无法打开文件：" + path);
        return result;
    }
    std::string line;
    int lineNo = 0;
    while (std::getline(in, line)) {
        ++lineNo;
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        auto fields = split(line);
        for (auto& field : fields) field = trim(field);
        if (fields.size() != 4 || fields[0].empty() || fields[2].size() < 6 ||
            (fields[1] != "student" && fields[1] != "teacher")) {
            ++result.failed;
            result.errors.push_back("第 " + std::to_string(lineNo) + " 行格式错误、账号已存在或初始密码少于 6 位。");
            continue;
        }
        const Role role = parseRole(fields[1]);
        if (addAccount(fields[0], role, fields[2], role == Role::Student ? fields[3] : "", nullptr)) {
            ++result.ok;
        } else {
            ++result.failed;
            result.errors.push_back("第 " + std::to_string(lineNo) + " 行关联学号无效或该学生已有账号。");
        }
    }
    log("批量导入账号", "成功 " + std::to_string(result.ok) + " 行，失败 " + std::to_string(result.failed) + " 行");
    return result;
}

UserAuthService::BatchResult UserAuthService::batchEnable(const std::vector<std::string>& usernames, bool enabled) {
    BatchResult result;
    if (!canManageAccounts()) {
        result.errors.push_back("无权限：只有管理员可以批量操作账号。");
        return result;
    }
    for (const auto& username : usernames) {
        if (setAccountEnabled(username, enabled, nullptr)) {
            ++result.ok;
        } else {
            ++result.failed;
            result.errors.push_back(username + "：账号不存在、角色不适用或不允许操作当前账号。");
        }
    }
    log(enabled ? "批量启用账号" : "批量禁用账号",
        "成功 " + std::to_string(result.ok) + " 个，失败 " + std::to_string(result.failed) + " 个");
    return result;
}

UserAuthService::BatchResult UserAuthService::batchRemove(const std::vector<std::string>& usernames) {
    BatchResult result;
    if (!canManageAccounts()) {
        result.errors.push_back("无权限：只有管理员可以批量操作账号。");
        return result;
    }
    for (const auto& username : usernames) {
        if (removeAccount(username, nullptr)) {
            ++result.ok;
        } else {
            ++result.failed;
            result.errors.push_back(username + "：账号不存在、为当前账号或最后一个管理员。");
        }
    }
    log("批量删除账号", "成功 " + std::to_string(result.ok) + " 个，失败 " + std::to_string(result.failed) + " 个");
    return result;
}

UserAuthService::BatchResult UserAuthService::resetAllPasswords(const std::string& newPassword) {
    BatchResult result;
    if (!canManageAccounts()) {
        result.errors.push_back("无权限：只有管理员可以重置全部密码。");
        return result;
    }
    if (newPassword.size() < 6) {
        result.errors.push_back("新密码至少需要 6 位。");
        return result;
    }
    for (auto& item : accounts_) {
        item.second.salt = makeSalt();
        item.second.digest = digest(item.second.salt, newPassword);
        item.second.failedAttempts = 0;
        item.second.locked = false;
        ++result.ok;
    }
    save(nullptr);
    log("重置全部账号密码", "共 " + std::to_string(result.ok) + " 个账号");
    return result;
}

std::string UserAuthConsole::loginPrompt() {
    const std::string username = ask("账号：");
    const std::string password = ask("密码：");
    const AuthResult result = service_.login(username, password);
    std::cout << result.message << "\n";
    return result.ok ? username : "";
}

void UserAuthConsole::changePasswordPrompt() {
    const std::string oldPassword = ask("当前密码：");
    const std::string newPassword = ask("新密码（至少 6 位）：");
    const std::string repeat = ask("再次输入新密码：");
    std::string error;
    if (service_.changePassword(oldPassword, newPassword, repeat, &error))
        std::cout << "密码已修改，下次登录请使用新密码。\n";
    else
        std::cout << error << "\n";
}

void UserAuthConsole::loginRecordsPrompt() {
    const auto records = service_.loginRecords(service_.currentRole() == Role::Student);
    std::cout << "\n时间\t账号\t身份\t结果\t详情\n";
    for (const auto& r : records)
        std::cout << r.time << "\t" << r.username << "\t" << r.role << "\t" << r.action << "\t" << r.detail << "\n";
    if (records.empty()) std::cout << "暂无登录记录。\n";
}

void UserAuthConsole::accountManagementPrompt() {
    if (!service_.canManageAccounts()) {
        std::cout << "无权限：只有管理员可以进入账号管理。\n";
        return;
    }
    for (;;) {
        std::cout << "\n账号管理：1. 列表  2. 新增  3. 重置密码  4. 启用/禁用  5. 解锁  "
                     "6. 删除  7. 批量操作  0. 返回\n";
        const int c = readInt("选择：", 0, 7);
        if (c == 0) return;
        std::string error;
        if (c == 1) {
            std::cout << "\n账号\t角色\t状态\t关联学号\t失败次数\t锁定\n";
            for (const auto& item : service_.accounts()) {
                const Account& a = item.second;
                std::cout << a.username << "\t" << roleName(a.role) << "\t" << (a.enabled ? "启用" : "禁用")
                          << "\t" << a.studentId << "\t" << a.failedAttempts << "\t" << (a.locked ? "是" : "否") << "\n";
            }
        } else if (c == 2) {
            const std::string username = ask("新账号：");
            std::cout << "1. 学生  2. 教师  3. 超级管理员\n";
            const int roleChoice = readInt("角色：", 1, 3);
            const Role role = roleChoice == 1 ? Role::Student : (roleChoice == 2 ? Role::Teacher : Role::Admin);
            const std::string studentId = role == Role::Student ? ask("关联学号：") : "";
            const std::string password = ask("初始密码（至少 6 位）：");
            if (service_.addAccount(username, role, password, studentId, &error)) std::cout << "账号已创建。\n";
            else std::cout << error << "\n";
        } else if (c == 3) {
            const std::string username = ask("账号：");
            const std::string password = ask("新密码（至少 6 位）：");
            if (service_.resetPassword(username, password, &error)) std::cout << "密码已重置。\n";
            else std::cout << error << "\n";
        } else if (c == 4) {
            const std::string username = ask("账号：");
            const bool enable = confirm("启用该账号？选 n 为禁用");
            if (service_.setAccountEnabled(username, enable, &error)) std::cout << "账号状态已更新。\n";
            else std::cout << error << "\n";
        } else if (c == 5) {
            const std::string username = ask("账号：");
            if (service_.unlockAccount(username, &error)) std::cout << "账号已解锁，失败次数已清零。\n";
            else std::cout << error << "\n";
        } else if (c == 6) {
            const std::string username = ask("账号：");
            if (!confirm("确认删除该账号？")) continue;
            if (service_.removeAccount(username, &error)) std::cout << "账号已删除。\n";
            else std::cout << error << "\n";
        } else {
            std::cout << "1. 批量导入文件  2. 批量禁用/启用  3. 批量删除  4. 重置全部密码\n";
            const int d = readInt("选择：", 1, 4);
            if (d == 1) {
                const auto result = service_.importAccountsFromFile(ask("文件路径（账号|student或teacher|初始密码|学号）："));
                std::cout << "成功 " << result.ok << " 行，失败 " << result.failed << " 行。\n";
                for (const auto& e : result.errors) std::cout << "  " << e << "\n";
            } else if (d == 2 || d == 3) {
                const auto names = splitNames(ask("账号列表（英文逗号分隔）："));
                const auto result = d == 2
                    ? service_.batchEnable(names, confirm("启用？选 n 为禁用"))
                    : service_.batchRemove(names);
                std::cout << "成功 " << result.ok << " 个，失败 " << result.failed << " 个。\n";
                for (const auto& e : result.errors) std::cout << "  " << e << "\n";
            } else {
                const std::string password = ask("统一新密码（至少 6 位）：");
                const auto result = service_.resetAllPasswords(password);
                std::cout << "已重置 " << result.ok << " 个账号。\n";
                for (const auto& e : result.errors) std::cout << "  " << e << "\n";
            }
        }
    }
}

} // namespace group18
