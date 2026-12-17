#include <algorithm>
#include <array>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <exception>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <numeric>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>
#include <sys/stat.h>

#ifdef _MSC_VER
#pragma execution_character_set("utf-8")
#endif

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <direct.h>
#else
#include <dirent.h>
#endif

using namespace std;

// Small C++14 path and directory helpers for this console project.
namespace fs {
    class path {
        std::string value_;
    public:
        path() {}
        path(const std::string& value) : value_(value) {}
        path(const char* value) : value_(value ? value : "") {}
        std::string str() const { return value_; }
        path filename() const {
            const size_t pos = value_.find_last_of("/\\");
            return path(pos == std::string::npos ? value_ : value_.substr(pos + 1));
        }
        path operator/(const std::string& rhs) const {
            if (value_.empty() || value_ == ".")return path(value_.empty() ? rhs : ("." + std::string(1, '/') + rhs));
            if (value_.back() == '/' || value_.back() == '\\')return path(value_ + rhs);
            return path(value_ + "/" + rhs);
        }
        path operator/(const char* rhs) const { return *this / std::string(rhs ? rhs : ""); }
        path operator/(const path& rhs) const { return *this / rhs.value_; }
        bool operator<(const path& other) const { return value_ < other.value_; }
    };

    inline path current_path() { return path(""); }
    inline path u8path(const string& value) { return path(value); }

    inline bool is_directory(const path& p) {
#ifdef _WIN32
        struct _stat info;
        if (_stat(p.str().c_str(), &info) != 0)return false;
        return (info.st_mode & _S_IFDIR) != 0;
#else
        struct stat info;
        if (stat(p.str().c_str(), &info) != 0)return false;
        return S_ISDIR(info.st_mode);
#endif
    }

    inline bool exists(const path& p) {
#ifdef _WIN32
        struct _stat info;
        return _stat(p.str().c_str(), &info) == 0;
#else
        struct stat info;
        return stat(p.str().c_str(), &info) == 0;
#endif
    }

    inline bool create_directories(const path& p) {
        string value = p.str();
        if (value.empty())return false;
        for (char& c : value)if (c == '\\')c = '/';
        string current; size_t start = 0;
#ifdef _WIN32
        if (value.size() >= 2 && value[1] == ':') { current = value.substr(0, 2); start = 2; }
#endif
        if (!value.empty() && value[0] == '/') { current = "/"; start = 1; }
        while (start <= value.size()) {
            const size_t end = value.find('/', start);
            const string part = value.substr(start, end == string::npos ? string::npos : end - start);
            if (!part.empty() && part != ".") {
                if (!current.empty() && current != "/")current += "/";
                current += part;
                if (!is_directory(path(current))) {
#ifdef _WIN32
                    if (_mkdir(current.c_str()) != 0 && errno != EEXIST)return false;
#else
                    if (mkdir(current.c_str(), 0755) != 0 && errno != EEXIST)return false;
#endif
                }
            }
            if (end == string::npos)break;
            start = end + 1;
        }
        return is_directory(p);
    }

    enum class copy_options { overwrite_existing };

    inline bool copy_file(const path& from, const path& to, copy_options) {
        ifstream input(from.str().c_str(), ios::binary);
        if (!input)return false;
        ofstream output(to.str().c_str(), ios::binary | ios::trunc);
        if (!output)return false;
        output << input.rdbuf();
        return static_cast<bool>(output);
    }

    inline bool remove(const path& p) { return std::remove(p.str().c_str()) == 0; }

    class directory_entry {
        path value_;
    public:
        explicit directory_entry(const path& value) :value_(value) {}
        bool is_directory() const { return fs::is_directory(value_); }
        fs::path getPath() const { return value_; }
    };

    class directory_iterator {
        vector<directory_entry> entries_;
    public:
        explicit directory_iterator(const path& directory) {
#ifdef _WIN32
            WIN32_FIND_DATAA data;
            const string pattern = directory.str() + "\\*";
            HANDLE handle = FindFirstFileA(pattern.c_str(), &data);
            if (handle == INVALID_HANDLE_VALUE)return;
            do {
                if (strcmp(data.cFileName, ".") != 0 && strcmp(data.cFileName, "..") != 0)
                    entries_.push_back(directory_entry(directory / data.cFileName));
            } while (FindNextFileA(handle, &data));
            FindClose(handle);
#else
            DIR* handle = opendir(directory.str().c_str());
            if (!handle)return;
            struct dirent* entry;
            while ((entry = readdir(handle)) != nullptr) {
                if (strcmp(entry->d_name, ".") != 0 && strcmp(entry->d_name, "..") != 0)
                    entries_.push_back(directory_entry(directory / entry->d_name));
            }
            closedir(handle);
#endif
        }
        vector<directory_entry>::const_iterator begin() const { return entries_.begin(); }
        vector<directory_entry>::const_iterator end() const { return entries_.end(); }
    };
} // namespace fs

namespace {

    string trim(const string& value) {
        const auto first = value.find_first_not_of(" \t\r\n");
        if (first == string::npos) return "";
        const auto last = value.find_last_not_of(" \t\r\n");
        return value.substr(first, last - first + 1);
    }

    string ask(const string& prompt) {
        cout << prompt;
        string value;
        getline(cin, value);
        return trim(value);
    }

    int readInt(const string& prompt, int low, int high) {
        while (true) {
            const string value = ask(prompt);
            try {
                size_t used = 0;
                const long result = stol(value, &used);
                if (used == value.size() && result >= low && result <= high)
                    return static_cast<int>(result);
            }
            catch (...) {}
            cout << "输入无效，请输入 " << low << " 到 " << high << " 之间的整数。\n";
        }
    }

    double readDouble(const string& prompt, double low, double high) {
        while (true) {
            const string value = ask(prompt);
            try {
                size_t used = 0;
                const double result = stod(value, &used);
                if (used == value.size() && result >= low && result <= high)
                    return result;
            }
            catch (...) {}
            cout << "输入无效，请输入 " << low << " 到 " << high << " 之间的数值。\n";
        }
    }

    bool confirm(const string& prompt) {
        while (true) {
            const string value = ask(prompt + "（y/n）：");
            if (value == "y" || value == "Y") return true;
            if (value == "n" || value == "N") return false;
            cout << "请输入 y 或 n。\n";
        }
    }

    string nowText() {
        const time_t now = time(nullptr);
        tm local{};
#ifdef _WIN32
        localtime_s(&local, &now);
#else
        localtime_r(&now, &local);
#endif
        ostringstream out;
        out << put_time(&local, "%Y-%m-%d %H:%M:%S");
        return out.str();
    }

    string fileStamp() {
        static unsigned int sequence = 0;
        const time_t now = time(nullptr);
        tm local{};
#ifdef _WIN32
        localtime_s(&local, &now);
#else
        localtime_r(&now, &local);
#endif
        ostringstream out;
        out << put_time(&local, "%Y%m%d_%H%M%S") << "_" << ++sequence;
        return out.str();
    }

    string encode(const string& value) {
        static const char* hex = "0123456789ABCDEF";
        string out;
        for (unsigned char c : value) {
            if (c == '%' || c == '|' || c == '\n' || c == '\r') {
                out.push_back('%');
                out.push_back(hex[c >> 4]);
                out.push_back(hex[c & 15]);
            }
            else out.push_back(static_cast<char>(c));
        }
        return out;
    }

    int hexValue(char c) {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        return -1;
    }

    string decode(const string& value) {
        string out;
        for (size_t i = 0; i < value.size(); ++i) {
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

    vector<string> split(const string& line, char separator = '|') {
        vector<string> fields;
        string field;
        istringstream in(line);
        while (getline(in, field, separator)) fields.push_back(field);
        if (!line.empty() && line.back() == separator) fields.emplace_back();
        return fields;
    }

    // ==================== 用户与权限模块：密码学基础设施 ====================
    // 负责人：彭子轩（25531017），对应分工 S1/T1 账号与登录、A1 账号管理、A2 权限、C1 登录锁定。
    //
    // sha256：手写 SHA-256 摘要算法（不依赖任何第三方库，保证工程可离线编译）。
    // 作用是把任意字符串压成固定 64 位十六进制摘要，用于密码不可逆存储。
    // 为什么不用明文：accounts.txt 是纯文本文件，若直接存密码，任何人打开都能看到，
    //   所以只存「加盐后的哈希值」，登录时重新计算哈希再比对，无法从文件反推原密码。
    // 算法流程：填充消息 -> 按 512 位分块 -> 64 轮压缩函数 -> 拼接 8 个状态字输出。
    string sha256(const string& input) {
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
        vector<uint8_t> data(input.begin(), input.end());
        const uint64_t bitLength = static_cast<uint64_t>(data.size()) * 8;
        data.push_back(0x80);
        while (data.size() % 64 != 56) data.push_back(0);
        for (int i = 7; i >= 0; --i) data.push_back(static_cast<uint8_t>(bitLength >> (i * 8)));
        uint32_t h[8] = { 0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19 };
        for (size_t block = 0; block < data.size(); block += 64) {
            uint32_t w[64]{};
            for (int i = 0; i < 16; ++i) {
                const size_t p = block + static_cast<size_t>(i) * 4;
                w[i] = (static_cast<uint32_t>(data[p]) << 24) | (static_cast<uint32_t>(data[p + 1]) << 16) |
                    (static_cast<uint32_t>(data[p + 2]) << 8) | data[p + 3];
            }
            for (int i = 16; i < 64; ++i) {
                const uint32_t s0 = ((w[i - 15] >> 7) | (w[i - 15] << 25)) ^ ((w[i - 15] >> 18) | (w[i - 15] << 14)) ^ (w[i - 15] >> 3);
                const uint32_t s1 = ((w[i - 2] >> 17) | (w[i - 2] << 15)) ^ ((w[i - 2] >> 19) | (w[i - 2] << 13)) ^ (w[i - 2] >> 10);
                w[i] = w[i - 16] + s0 + w[i - 7] + s1;
            }
            uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
            for (int i = 0; i < 64; ++i) {
                const uint32_t s1 = ((e >> 6) | (e << 26)) ^ ((e >> 11) | (e << 21)) ^ ((e >> 25) | (e << 7));
                const uint32_t ch = (e & f) ^ ((~e) & g);
                const uint32_t t1 = hh + s1 + ch + k[i] + w[i];
                const uint32_t s0 = ((a >> 2) | (a << 30)) ^ ((a >> 13) | (a << 19)) ^ ((a >> 22) | (a << 10));
                const uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
                const uint32_t t2 = s0 + maj;
                hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
            }
            h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
        }
        ostringstream out;
        out << hex << setfill('0');
        for (uint32_t value : h) out << setw(8) << value;
        return out.str();
    }

    // makeSalt：为每个账号生成一段随机「盐值」。
    // 盐的作用是让两个密码相同的人得到不同的哈希，防止用彩虹表/字典批量撞库。
    // 这里用系统随机源 random_device 播种 mt19937_64，生成两个 64 位随机数拼成十六进制字符串。
    string makeSalt() {
        random_device rd;
        mt19937_64 gen(rd());
        uniform_int_distribution<uint64_t> dist;
        ostringstream out;
        out << hex << dist(gen) << dist(gen);
        return out.str();
    }

    // passwordDigest：全系统唯一的密码哈希口径 = SHA256(盐 + ":" + 密码)。
    // 登录校验、改密、管理员重置密码、批量导入都调用这个函数，保证格式一致；
    // 只要口径统一，存在文件里的 digest 才能被任何入口正确验证。
    string passwordDigest(const string& salt, const string& password) {
        return sha256(salt + ":" + password);
    }

    // Role：三类角色枚举，是权限模型（A2）的基础。
    //   Student 只读本人数据；Teacher 只能操作本班；Admin 全局管理。
    enum class Role { Student, Teacher, Admin };

    // roleName / roleCode / parseRole：角色在「界面显示」「文件存储」「文件读取」之间的转换。
    // roleName 用于菜单和日志里的中文显示；roleCode 把枚举写成 accounts.txt 里的英文标记；
    // parseRole 是逆过程，读文件时把英文标记还原成枚举。
    string roleName(Role role) {
        if (role == Role::Student) return "学生";
        if (role == Role::Teacher) return "教师";
        return "超级管理员";
    }

    string roleCode(Role role) {
        if (role == Role::Student) return "student";
        if (role == Role::Teacher) return "teacher";
        return "admin";
    }

    Role parseRole(const string& value) {
        if (value == "student") return Role::Student;
        if (value == "teacher") return Role::Teacher;
        return Role::Admin;
    }

    // Account：一个登录账号在内存中的完整状态，对应 accounts.txt 的一行（共 8 个字段）。
    // 字段与文件行一一对应，顺序不能随意变动，否则读写会错位：
    //   账号|角色|salt|digest|是否启用|关联学号|连续失败次数|是否锁定
    struct Account {
        string username;          // 登录账号名（唯一标识，作为 accounts 这个 map 的 key）
        Role role = Role::Student;// 角色：决定能进哪个菜单、能访问哪些数据
        string salt;              // 随机盐（配合 digest 验证密码，不存明文）
        string digest;            // 密码摘要 = sha256(salt:密码)
        bool enabled = true;      // 启用状态；管理员禁用后该账号立即无法登录
        string studentId;         // 学生账号专属：关联的学号，用于把账号和学生档案绑起来
        int failedAttempts = 0;   // C1：连续登录失败次数，达到 3 次就锁定（成功登录会清零）
        bool locked = false;      // C1：锁定标记；为 true 时即使密码正确也拒绝登录，需管理员解锁
    };

    struct Student {
        string id, name, gender, grade, classId, contact;
    };

    struct SchoolClass {
        string id, name, grade, teacherUsername;
    };

    struct Subject {
        string code, name;
        double credits = 1;
    };

    struct LogEntry {
        string time, username, role, action, detail;
    };

    class GradeSystem {
        fs::path root = fs::current_path() / "data";
        map<string, Account> accounts;
        map<string, Student> students;
        map<string, SchoolClass> classes;
        map<string, Subject> subjects;
        map<string, map<string, double>> grades;
        vector<LogEntry> logs;
        string currentUser;

        // me：返回当前登录账号的可写指针；未登录或账号已失效时返回 nullptr。
        // 改密等「修改当前用户自身」的操作都通过它拿到 Account，调用方必须先判空。
        Account* me() {
            auto it = accounts.find(currentUser);
            return it == accounts.end() ? nullptr : &it->second;
        }

        // currentRoleName：当前登录者的角色中文名，主要用于日志里的「身份」字段。
        string currentRoleName() const {
            auto it = accounts.find(currentUser);
            return it == accounts.end() ? "未知" : roleName(it->second.role);
        }

        bool writeLines(const string& filename, const vector<vector<string>>& rows) {
            ofstream out((root / filename).str().c_str(), ios::binary | ios::trunc);
            if (!out) return false;
            for (const auto& row : rows) {
                for (size_t i = 0; i < row.size(); ++i) {
                    if (i) out << '|';
                    out << encode(row[i]);
                }
                out << '\n';
            }
            return static_cast<bool>(out);
        }

        vector<vector<string>> readLines(const string& filename) {
            vector<vector<string>> rows;
            ifstream in((root / filename).str().c_str(), ios::binary);
            string line;
            while (getline(in, line)) {
                if (line.empty()) continue;
                auto fields = split(line);
                for (auto& field : fields) field = decode(field);
                rows.push_back(move(fields));
            }
            return rows;
        }

        // saveAccounts：把内存中的账号表整体写回 data/accounts.txt。
        // 每次账号状态变化（新增/删除/禁用/改密/登录失败计数/解锁）都会调用它，
        // 这样「重启后状态保持」的验收点才能成立——内存数据必须落盘。
        // 注意字段顺序必须与 load() 读取顺序一致，且 C1 的两个新字段放在最后。
        void saveAccounts() {
            vector<vector<string>> rows;
            for (const auto& item : accounts) {
                const Account& a = item.second;
                rows.push_back({ a.username, roleCode(a.role), a.salt, a.digest, a.enabled ? "1" : "0", a.studentId, to_string(a.failedAttempts), a.locked ? "1" : "0" });
            }
            writeLines("accounts.txt", rows);
        }

        void saveStudents() {
            vector<vector<string>> rows;
            for (const auto& item : students) { const Student& s = item.second; rows.push_back({ s.id,s.name,s.gender,s.grade,s.classId,s.contact }); }
            writeLines("students.txt", rows);
        }

        void saveClasses() {
            vector<vector<string>> rows;
            for (const auto& item : classes) { const SchoolClass& c = item.second; rows.push_back({ c.id,c.name,c.grade,c.teacherUsername }); }
            writeLines("classes.txt", rows);
        }

        void saveSubjects() {
            vector<vector<string>> rows;
            for (const auto& item : subjects) { const Subject& s = item.second; rows.push_back({ s.code,s.name,to_string(s.credits) }); }
            writeLines("subjects.txt", rows);
        }

        void saveGrades() {
            vector<vector<string>> rows;
            for (const auto& studentPair : grades)
                for (const auto& subjectPair : studentPair.second)
                    rows.push_back({ studentPair.first,subjectPair.first,to_string(subjectPair.second) });
            writeLines("grades.txt", rows);
        }

        void saveLogs() {
            vector<vector<string>> rows;
            for (const auto& l : logs) rows.push_back({ l.time,l.username,l.role,l.action,l.detail });
            writeLines("logs.txt", rows);
        }

        // load：程序启动时把 data 目录下所有文本文件读进内存（构造函数里调用一次）。
        // 账号部分要点：
        //   1) 只接受角色是 student/teacher/admin 的合法行，脏数据直接跳过，避免非法账号混入；
        //   2) 兼容旧文件：早期 accounts.txt 只有 6 字段，第 7/8 字段缺失时按 0/false 处理；
        //   3) 加锁防绕过：若失败次数已经 >=3（哪怕文件里 locked 被手改成 0），仍强制视为锁定，
        //      这样学生无法通过编辑文本文件绕过 C1 锁定。
        void load() {
            fs::create_directories(root);
            for (const auto& r : readLines("accounts.txt")) if (r.size() >= 6 && (r[1] == "student" || r[1] == "teacher" || r[1] == "admin")) {
                Account a{ r[0],parseRole(r[1]),r[2],r[3],r[4] == "1",r[5],0,false };
                if (r.size() >= 7) { try { a.failedAttempts = max(0, stoi(r[6])); } catch (...) { a.failedAttempts = 0; } }
                if (r.size() >= 8) a.locked = r[7] == "1";
                if (a.failedAttempts >= 3) a.locked = true;   // 防止手改文件绕过锁定
                accounts[a.username] = a;
            }
            for (const auto& r : readLines("students.txt")) if (r.size() >= 6) {
                Student s{ r[0],r[1],r[2],r[3],r[4],r[5] }; students[s.id] = s;
            }
            for (const auto& r : readLines("classes.txt")) if (r.size() >= 4) {
                SchoolClass c{ r[0],r[1],r[2],r[3] }; classes[c.id] = c;
            }
            for (const auto& r : readLines("subjects.txt")) if (r.size() >= 3) {
                try { subjects[r[0]] = Subject{ r[0],r[1],stod(r[2]) }; }
                catch (...) {}
            }
            for (const auto& r : readLines("grades.txt")) if (r.size() >= 3) {
                try {
                    double score = stod(r[2]);
                    if (score >= 0 && score <= 100) grades[r[0]][r[1]] = score;
                }
                catch (...) {}
            }
            for (const auto& r : readLines("logs.txt")) if (r.size() >= 5)
                logs.push_back({ r[0],r[1],r[2],r[3],r[4] });
            // 首次启动引导：若 accounts.txt 没有任何账号，自动创建超级管理员 admin/admin123。
            // 否则新用户第一次打开程序没有任何账号可登录，系统无法自助注册（账号一律由管理员创建）。
            if (accounts.empty()) {
                const string salt = makeSalt();
                accounts["admin"] = Account{ "admin",Role::Admin,salt,passwordDigest(salt,"admin123"),true,"",0,false };
                saveAccounts();
                cout << "首次启动：已创建超级管理员账号 admin，初始密码 admin123。请登录后立即修改密码。\n";
            }
        }

        // logAction：统一的操作日志写入口（日志体系由王斯宁定义格式，各模块都调用它）。
        // 登录成功/失败、账号增删改、改密、解锁等事件都通过这里落盘到 logs.txt。
        // 账号未登录时（如登录失败）username 记为「未登录」，真实尝试的账号写在 detail 里，
        // 既不泄露账号是否存在，又能追溯本次尝试。
        void logAction(const string& action, const string& detail = "") {
            logs.push_back({ nowText(),currentUser.empty() ? "未登录" : currentUser,currentRoleName(),action,detail });
            saveLogs();
        }

        void saveAll() {
            saveAccounts(); saveStudents(); saveClasses(); saveSubjects(); saveGrades(); saveLogs();
        }

        // ==================== 权限校验（A2）====================
        // 设计原则：菜单层按角色显示入口（学生看不到账号管理），服务层再做二次校验。
        // 即使有人绕过菜单直接调用函数，权限函数也会拒绝，避免越权。
        //
        // isTeacherOf：判断 username 是不是 classId 这个班的班主任。
        // 班级数据里用 teacherUsername 记录班主任，这是「教师只能操作本班」判定的依据。
        bool isTeacherOf(const string& username, const string& classId) const {
            auto it = classes.find(classId);
            return it != classes.end() && it->second.teacherUsername == username;
        }

        // classIdsInScope：返回当前账号「有权访问的班级编号集合」，是很多功能的统一入口。
        //   管理员 -> 所有班级；
        //   教师   -> 仅自己担任班主任的班级；
        //   学生   -> 仅自己档案所属的班级（通过 studentId 找到学生档案再取 classId）。
        // 上层菜单（选班级列表、成绩管理、排名、统计）都基于它过滤，确保看不到范围外的班级。
        vector<string> classIdsInScope() const {
            vector<string> ids;
            auto it = accounts.find(currentUser);
            if (it == accounts.end()) return ids;
            if (it->second.role == Role::Admin) {
                for (const auto& item : classes) ids.push_back(item.first);
            }
            else if (it->second.role == Role::Teacher) {
                for (const auto& item : classes) if (item.second.teacherUsername == currentUser) ids.push_back(item.first);
            }
            else {
                auto s = students.find(it->second.studentId);
                if (s != students.end() && classes.count(s->second.classId)) ids.push_back(s->second.classId);
            }
            return ids;
        }

        // canAccessStudent：服务层二次校验的核心——判断当前账号能否访问某个学生档案。
        // 三条规则对应三类角色（未登录/账号不存在/学生不存在一律拒绝）：
        //   管理员 -> 放行任意学生；
        //   教师   -> 只有该学生属于自己带的班才放行（调用 isTeacherOf）；
        //   学生   -> 只有 studentId 等于自己关联学号才放行，即「只看本人」。
        // 学生信息查询、成绩录入/查看、档案编辑等入口都应先调用它。
        bool canAccessStudent(const string& studentId) const {
            auto a = accounts.find(currentUser);
            auto s = students.find(studentId);
            if (a == accounts.end() || s == students.end()) return false;
            if (a->second.role == Role::Admin) return true;
            if (a->second.role == Role::Teacher) return isTeacherOf(currentUser, s->second.classId);
            return a->second.studentId == studentId;
        }

        string chooseClass(const string& prompt = "请选择班级") {
            const auto ids = classIdsInScope();
            if (ids.empty()) { cout << "当前账号没有可访问的班级。\n"; return ""; }
            if (ids.size() == 1) return ids.front();
            cout << prompt << "：\n";
            for (size_t i = 0; i < ids.size(); ++i)
                cout << "  " << i + 1 << ". " << classes.at(ids[i]).name << "（" << ids[i] << "）\n";
            return ids[static_cast<size_t>(readInt("序号：", 1, static_cast<int>(ids.size())) - 1)];
        }

        string chooseAnyClass() {
            if (classes.empty()) { cout << "请先创建班级。\n"; return ""; }
            cout << "班级列表：\n";
            vector<string> ids;
            for (const auto& item : classes) { ids.push_back(item.first); cout << "  " << ids.size() << ". " << item.second.name << "（" << item.first << "）\n"; }
            return ids[static_cast<size_t>(readInt("序号：", 1, static_cast<int>(ids.size())) - 1)];
        }

        string chooseStudentInClass(const string& classId) {
            vector<string> ids;
            for (const auto& item : students) if (item.second.classId == classId) ids.push_back(item.first);
            if (ids.empty()) { cout << "该班暂无学生。\n"; return ""; }
            cout << "学生列表：\n";
            for (size_t i = 0; i < ids.size(); ++i) cout << "  " << i + 1 << ". " << students.at(ids[i]).name << "（" << ids[i] << "）\n";
            return ids[static_cast<size_t>(readInt("序号：", 1, static_cast<int>(ids.size())) - 1)];
        }

        vector<string> subjectCodes() const {
            vector<string> codes;
            for (const auto& item : subjects) codes.push_back(item.first);
            return codes;
        }

        double totalFor(const string& id) const {
            double total = 0;
            auto it = grades.find(id);
            if (it != grades.end()) for (const auto& item : it->second) total += item.second;
            return total;
        }

        double averageFor(const string& id) const {
            auto it = grades.find(id);
            return it == grades.end() || it->second.empty() ? 0 : totalFor(id) / it->second.size();
        }

        string scoreText(double score) const {
            ostringstream out; out << fixed << setprecision(1) << score; return out.str();
        }

        void listStudents(const string& classId, bool withScores = false) const {
            cout << "\n学号         姓名       性别 年级   班级       联系方式";
            if (withScores) cout << "       总分    平均分";
            cout << "\n" << string(withScores ? 78 : 62, '-') << "\n";
            bool found = false;
            for (const auto& item : students) if (item.second.classId == classId) {
                const string& id = item.first; const Student& s = item.second;
                found = true;
                cout << left << setw(13) << s.id << setw(11) << s.name << setw(5) << s.gender
                    << setw(7) << s.grade << setw(11) << classes.at(s.classId).name << setw(14) << s.contact;
                if (withScores) cout << setw(10) << scoreText(totalFor(id)) << scoreText(averageFor(id));
                cout << "\n";
            }
            if (!found) cout << "该班暂无学生。\n";
        }

        void addStudent() {
            Student s;
            s.id = ask("学号：");
            if (s.id.empty() || students.count(s.id)) { cout << "学号不能为空或已存在。\n"; return; }
            s.name = ask("姓名："); s.gender = ask("性别："); s.grade = ask("年级：");
            s.classId = chooseAnyClass(); if (s.classId.empty()) return;
            s.contact = ask("联系方式：");
            students[s.id] = s; saveStudents();
            logAction("新增学生", s.id + " " + s.name);
            cout << "学生信息已保存。\n";
        }

        void editStudent(const string& id, bool allowMove) {
            auto it = students.find(id);
            if (it == students.end() || !canAccessStudent(id)) { cout << "学生不存在或无权访问。\n"; return; }
            auto& s = it->second;
            cout << "留空表示保持原值。\n";
            string v = ask("姓名（" + s.name + "）："); if (!v.empty()) s.name = v;
            v = ask("性别（" + s.gender + "）："); if (!v.empty()) s.gender = v;
            v = ask("年级（" + s.grade + "）："); if (!v.empty()) s.grade = v;
            v = ask("联系方式（" + s.contact + "）："); if (!v.empty()) s.contact = v;
            if (allowMove && confirm("调整学生班级？")) { const string newClass = chooseAnyClass(); if (!newClass.empty()) s.classId = newClass; }
            saveStudents(); logAction("修改学生信息", id); cout << "学生信息已更新。\n";
        }

        void deleteStudent() {
            const string id = ask("要删除的学号：");
            auto it = students.find(id);
            if (it == students.end()) { cout << "未找到该学生。\n"; return; }
            if (!confirm("将删除学生档案、对应成绩和学生账号，确认继续？")) return;
            students.erase(it); grades.erase(id);
            for (auto a = accounts.begin(); a != accounts.end();) {
                if (a->second.role == Role::Student && a->second.studentId == id) a = accounts.erase(a); else ++a;
            }
            saveAll(); logAction("删除学生", id); cout << "学生及关联数据已删除。\n";
        }

        void addClass() {
            SchoolClass c;
            c.id = ask("班级编号：");
            if (c.id.empty() || classes.count(c.id)) { cout << "编号不能为空或已存在。\n"; return; }
            c.name = ask("班级名称："); c.grade = ask("年级：");
            if (confirm("现在指定班主任账号？")) {
                c.teacherUsername = ask("教师账号：");
                auto it = accounts.find(c.teacherUsername);
                if (it == accounts.end() || it->second.role != Role::Teacher) { cout << "教师账号不存在，班级将暂不分配教师。\n"; c.teacherUsername = ""; }
            }
            classes[c.id] = c; saveClasses(); logAction("新增班级", c.id + " " + c.name); cout << "班级已保存。\n";
        }

        void editClass() {
            const string id = chooseAnyClass(); if (id.empty()) return;
            auto& c = classes[id];
            string v = ask("班级名称（" + c.name + "，留空不改）："); if (!v.empty()) c.name = v;
            v = ask("年级（" + c.grade + "，留空不改）："); if (!v.empty()) c.grade = v;
            if (confirm("重新指定班主任？")) {
                v = ask("教师账号（留空表示取消分配）：");
                if (v.empty()) c.teacherUsername = "";
                else if (accounts.count(v) && accounts[v].role == Role::Teacher) c.teacherUsername = v;
                else cout << "教师账号不存在，原分配保持不变。\n";
            }
            saveClasses(); logAction("修改班级", id); cout << "班级已更新。\n";
        }

        void deleteClass() {
            const string id = chooseAnyClass(); if (id.empty())return;
            for (const auto& item : students) if (item.second.classId == id) { cout << "班级仍有学生，请先调整或删除学生档案。\n"; return; }
            if (!confirm("确认删除班级？"))return;
            classes.erase(id); saveClasses(); logAction("删除班级", id); cout << "班级已删除。\n";
        }

        void listClasses() const {
            cout << "\n班级编号\t班级名称\t年级\t班主任账号\n";
            for (const auto& item : classes) cout << item.first << "\t" << item.second.name << "\t" << item.second.grade << "\t" << (item.second.teacherUsername.empty() ? "未分配" : item.second.teacherUsername) << "\n";
            if (classes.empty())cout << "暂无班级。\n";
        }

        void addSubject() {
            Subject s; s.code = ask("科目代码：");
            if (s.code.empty() || subjects.count(s.code)) { cout << "科目代码不能为空或已存在。\n"; return; }
            s.name = ask("科目名称："); s.credits = readDouble("学分（0.5-10）：", 0.5, 10);
            subjects[s.code] = s; saveSubjects(); logAction("新增科目", s.code + " " + s.name); cout << "科目已保存。\n";
        }

        void editSubject() {
            if (subjects.empty()) { cout << "暂无科目。\n"; return; }
            for (const auto& item : subjects)cout << item.first << "  " << item.second.name << "（" << item.second.credits << " 学分）\n";
            const string code = ask("科目代码："); auto it = subjects.find(code);
            if (it == subjects.end()) { cout << "未找到科目。\n"; return; }
            string v = ask("科目名称（留空不改）："); if (!v.empty())it->second.name = v;
            if (confirm("修改学分？"))it->second.credits = readDouble("学分（0.5-10）：", 0.5, 10);
            saveSubjects(); logAction("修改科目", code); cout << "科目已更新。\n";
        }

        void deleteSubject() {
            const string code = ask("要删除的科目代码：");
            if (!subjects.count(code)) { cout << "未找到科目。\n"; return; }
            if (!confirm("删除科目将一并删除该科目所有成绩，确认继续？"))return;
            subjects.erase(code); for (auto& item : grades)item.second.erase(code);
            saveSubjects(); saveGrades(); logAction("删除科目", code); cout << "科目及关联成绩已删除。\n";
        }

        // ==================== 账号管理（A1，仅管理员可用）====================
        // accountList：列出所有账号。额外显示「失败次数/锁定」两列，方便管理员
        // 现场看到哪个账号因 C1 被锁、需要解锁。
        void accountList() const {
            cout << "\n账号\t角色\t状态\t失败次数\t锁定\t关联学号\n";
            for (const auto& item : accounts)cout << item.first << "\t" << roleName(item.second.role) << "\t" << (item.second.enabled ? "启用" : "禁用") << "\t" << item.second.failedAttempts << "\t" << (item.second.locked ? "是" : "否") << "\t" << item.second.studentId << "\n";
        }

        // addAccount：管理员新增账号。系统不开放自助注册，所有账号都由管理员创建。
        // 校验点：账号名非空且不重复；学生账号必须关联「已存在」的学生档案，
        // 且一个学生只能有一个登录账号（防止一人多号）；初始密码至少 6 位。
        // 密码经 makeSalt + passwordDigest 加盐哈希后才写入，不保存明文。
        void addAccount() {
            Account a; a.username = ask("新账号：");
            if (a.username.empty() || accounts.count(a.username)) { cout << "账号不能为空或已存在。\n"; return; }
            cout << "1. 学生  2. 教师  3. 超级管理员\n";
            const int r = readInt("角色：", 1, 3);
            a.role = r == 1 ? Role::Student : (r == 2 ? Role::Teacher : Role::Admin);
            if (a.role == Role::Student) {
                a.studentId = ask("关联学号：");
                if (!students.count(a.studentId)) { cout << "请先创建该学生档案。\n"; return; }
                for (const auto& item : accounts)if (item.second.role == Role::Student && item.second.studentId == a.studentId) { cout << "该学生已有登录账号。\n"; return; }
            }
            string password = ask("初始密码（至少6位）：");
            if (password.size() < 6) { cout << "密码至少需要6位，未创建账号。\n"; return; }
            a.salt = makeSalt(); a.digest = passwordDigest(a.salt, password); accounts[a.username] = a;
            saveAccounts(); logAction("新增账号", a.username + " " + roleName(a.role)); cout << "账号已创建。\n";
        }

        // manageAccount：对单个账号做重置密码/启停/删除/解锁。
        // 保护规则（验收常问）：
        //   1) 不能禁用或删除「当前正在使用」的账号，避免把自己锁在系统外；
        //   2) 不能删除/禁用最后一个启用的管理员，否则系统再无人能管理；
        //   3) 删除教师账号时，顺带清空其担任班主任的班级字段，避免班级指向不存在的账号（引用完整性）；
        //   4) 重置密码固定为 123456，并同时解锁、清零失败次数——这正是 C1 里管理员解救被锁账号的方式之一；
        //   5) 解锁（选项4）只清锁定状态与计数，不改密码。
        // 每次操作后 saveAccounts 落盘并 logAction 记日志。
        void manageAccount() {
            const string name = ask("账号："); auto it = accounts.find(name);
            if (it == accounts.end()) { cout << "未找到账号。\n"; return; }
            cout << "1. 重置密码  2. 启用/禁用  3. 删除账号  4. 解锁账号\n";
            switch (readInt("操作：", 1, 4)) {
            case 1: { const string p = "123456"; it->second.salt = makeSalt(); it->second.digest = passwordDigest(it->second.salt, p); it->second.failedAttempts = 0; it->second.locked = false; saveAccounts(); logAction("重置密码", name); cout << "密码已重置为 123456（同时解锁并清零失败次数），请通知用户登录后修改。\n"; break; }
            case 2:
                if (name == currentUser && it->second.enabled) { cout << "不能禁用当前登录账号。\n"; break; }
                it->second.enabled = !it->second.enabled; saveAccounts(); logAction(it->second.enabled ? "启用账号" : "禁用账号", name); cout << "账号状态已更新。\n"; break;
            case 3:
                if (name == currentUser) { cout << "不能删除当前登录账号。\n"; break; }
                if (it->second.role == Role::Admin) { size_t admins = 0; for (const auto& item : accounts)if (item.second.role == Role::Admin && item.second.enabled)++admins; if (admins <= 1 && it->second.enabled) { cout << "不能删除最后一个启用的管理员账号。\n"; break; } }
                if (!confirm("确认删除账号？"))break;
                if (it->second.role == Role::Teacher)for (auto& item : classes)if (item.second.teacherUsername == name)item.second.teacherUsername = "";
                accounts.erase(it); saveAccounts(); saveClasses(); logAction("删除账号", name); cout << "账号已删除。\n"; break;
            case 4:
                it->second.failedAttempts = 0; it->second.locked = false; saveAccounts(); logAction("解锁账号", name); cout << "账号已解锁，失败次数已清零。\n"; break;
            }
        }

        // batchImportAccounts：从 TXT 批量导入账号（A1 的批量能力）。
        // 文件每行格式：账号|student或teacher|初始密码|学生学号（教师学号留空），# 开头为注释。
        // 逐行校验并报出行号：字段数、账号重复、密码长度、角色合法、学生档案存在、学号是否已绑账号。
        // 合法行创建账号（同样加盐哈希），最后一次性落盘并记录成功/失败行数。
        void batchImportAccounts() {
            const string path = ask("账号文件路径（每行：账号|student或teacher|初始密码|学生学号；教师学号留空）：");
            ifstream in(fs::u8path(path).str().c_str(), ios::binary);
            if (!in) { cout << "无法打开文件。\n"; return; }
            string line; int lineNo = 0, ok = 0, bad = 0;
            while (getline(in, line)) {
                ++lineNo; line = trim(line); if (line.empty() || line[0] == '#')continue;
                auto fields = split(line); for (auto& field : fields)field = trim(field);
                if (fields.size() != 4 || fields[0].empty() || accounts.count(fields[0]) || fields[2].size() < 6 ||
                    (fields[1] != "student" && fields[1] != "teacher")) {
                    ++bad; cout << "第" << lineNo << "行格式错误、账号已存在或初始密码少于6位。\n"; continue;
                }
                Account a; a.username = fields[0]; a.role = fields[1] == "student" ? Role::Student : Role::Teacher;
                if (a.role == Role::Student) {
                    a.studentId = fields[3]; bool linked = false;
                    for (const auto& item : accounts)if (item.second.role == Role::Student && item.second.studentId == a.studentId)linked = true;
                    if (a.studentId.empty() || !students.count(a.studentId) || linked) { ++bad; cout << "第" << lineNo << "行关联学号无效或已有账号。\n"; continue; }
                }
                a.salt = makeSalt(); a.digest = passwordDigest(a.salt, fields[2]); accounts[a.username] = a; ++ok;
            }
            saveAccounts(); logAction("批量新增账号", "成功 " + to_string(ok) + " 行，失败 " + to_string(bad) + " 行");
            cout << "批量导入完成：成功 " << ok << " 行，失败 " << bad << " 行。\n";
        }

        // batchDisableOrDeleteAccounts：按逗号分隔的账号列表批量禁用或删除。
        // 安全约束：只处理学生/教师账号（跳过管理员），且跳过当前登录账号；
        // 删除教师时同样清理班主任引用。变更结果一次性落盘并记日志。
        void batchDisableOrDeleteAccounts() {
            cout << "1. 批量禁用学生/教师账号  2. 批量删除学生/教师账号\n";
            const int mode = readInt("选择：", 1, 2);
            const string input = ask("输入账号列表，以英文逗号分隔：");
            vector<string> names; istringstream stream(input); string name;
            while (getline(stream, name, ',')) { name = trim(name); if (!name.empty())names.push_back(name); }
            if (names.empty()) { cout << "账号列表为空。\n"; return; }
            if (mode == 2 && !confirm("确认删除列表中的学生/教师账号？"))return;
            int changed = 0;
            for (const auto& username : names) {
                auto it = accounts.find(username);
                if (it == accounts.end() || (it->second.role != Role::Student && it->second.role != Role::Teacher) || username == currentUser) {
                    cout << "跳过：" << username << "（账号不存在、角色不适用或不能删除当前账号）。\n"; continue;
                }
                if (mode == 1) { if (it->second.enabled) { it->second.enabled = false; ++changed; } }
                else {
                    if (it->second.role == Role::Teacher)for (auto& item : classes)if (item.second.teacherUsername == username)item.second.teacherUsername = "";
                    accounts.erase(it); ++changed;
                }
            }
            saveAccounts(); saveClasses(); logAction(mode == 1 ? "批量禁用账号" : "批量删除账号", "变更 " + to_string(changed) + " 个");
            cout << "已处理 " << changed << " 个账号。\n";
        }

        // resetAllPasswords：一键把所有账号密码重置为 123456（危险操作，需二次确认）。
        // 由于重置会同时解锁并清零失败次数，所以也能作为「批量解救被锁账号」的手段。
        // 每个账号都重新生成盐，避免重置后多个账号哈希相同。
        void resetAllPasswords() {
            if (!confirm("将所有账号密码重置为 123456，确认继续？"))return;
            for (auto& item : accounts) { item.second.salt = makeSalt(); item.second.digest = passwordDigest(item.second.salt, "123456"); item.second.failedAttempts = 0; item.second.locked = false; }
            saveAccounts(); logAction("重置全部账号密码", "共 " + to_string(accounts.size()) + " 个账号");
            cout << "全部账号密码已重置为 123456。请通知用户首次登录后修改。\n";
        }

        // ==================== 修改密码（S1/T1）====================
        // changePassword：当前登录者修改自己的密码，三类角色菜单都有入口。
        // 校验顺序：原密码正确 -> 新密码至少 6 位 -> 两次输入一致。
        // 全部通过后重新加盐生成摘要并落盘，因此重启后新密码仍生效；
        // 同时清零失败次数与锁定，保证改密后账号处于可用状态。
        void changePassword() {
            auto* a = me(); if (!a)return;   // 必须先拿到当前账号，未登录直接返回
            const string old = ask("当前密码：");
            if (passwordDigest(a->salt, old) != a->digest) { cout << "当前密码不正确。\n"; logAction("修改密码失败", "当前密码错误"); return; }
            const string next = ask("新密码（至少6位）：");
            if (next.size() < 6) { cout << "密码至少需要6位。\n"; return; }
            const string repeat = ask("再次输入新密码：");
            if (next != repeat) { cout << "两次密码不一致。\n"; return; }
            a->salt = makeSalt(); a->digest = passwordDigest(a->salt, next); a->failedAttempts = 0; a->locked = false; saveAccounts(); logAction("修改密码", "成功"); cout << "密码已修改。\n";
        }

        void showStudent(const Student& s, bool withGrades) const {
            cout << "\n学号：" << s.id << "  姓名：" << s.name << "  性别：" << s.gender << "  年级：" << s.grade
                << "  班级：" << (classes.count(s.classId) ? classes.at(s.classId).name : s.classId) << "  联系方式：" << s.contact << "\n";
            if (withGrades) {
                cout << "科目\t成绩\t学分\n";
                auto it = grades.find(s.id);
                if (it != grades.end())for (const auto& item : it->second) {
                    auto sub = subjects.find(item.first); cout << (sub == subjects.end() ? item.first : sub->second.name) << "\t" << scoreText(item.second) << "\t" << (sub == subjects.end() ? "-" : to_string(sub->second.credits)) << "\n";
                }
                cout << "总分：" << scoreText(totalFor(s.id)) << "  平均分：" << scoreText(averageFor(s.id)) << "\n";
            }
        }

        void recordGrade(const string& studentId) {
            if (!canAccessStudent(studentId)) { cout << "无权操作该学生的成绩。\n"; return; }
            if (subjects.empty()) { cout << "请先由管理员创建科目。\n"; return; }
            cout << "科目列表：\n"; for (const auto& item : subjects)cout << "  " << item.first << "  " << item.second.name << "\n";
            const string code = ask("科目代码："); if (!subjects.count(code)) { cout << "科目不存在。\n"; return; }
            const double score = readDouble("成绩（0-100）：", 0, 100);
            const bool existed = grades[studentId].count(code) > 0;
            grades[studentId][code] = score; saveGrades();
            logAction(existed ? "修改成绩" : "录入成绩", studentId + " " + code + " " + scoreText(score));
            cout << (existed ? "成绩已修改。\n" : "成绩已录入。\n");
        }

        void deleteGrade() {
            const string id = ask("学生学号：");
            if (!canAccessStudent(id)) { cout << "学生不存在或无权访问。\n"; return; }
            const string code = ask("科目代码：");
            auto studentIt = grades.find(id);
            if (studentIt == grades.end() || !studentIt->second.count(code)) { cout << "未找到该学生该科目的成绩。\n"; return; }
            if (!confirm("确认删除该成绩？"))return;
            studentIt->second.erase(code); saveGrades(); logAction("删除成绩", id + " " + code); cout << "成绩已删除。\n";
        }

        void importScores() {
            const string path = ask("成绩文本文件路径（每行：学号|科目代码|成绩，#开头为注释）：");
            ifstream in(fs::u8path(path).str().c_str(), ios::binary);
            if (!in) { cout << "无法打开文件。\n"; return; }
            string line; int lineNo = 0, ok = 0, bad = 0;
            while (getline(in, line)) {
                ++lineNo; line = trim(line); if (line.empty() || line[0] == '#')continue;
                const auto fields = split(line);
                if (fields.size() != 3 || !students.count(fields[0]) || !subjects.count(fields[1])) { ++bad; cout << "第" << lineNo << "行格式错误或学号/科目不存在。\n"; continue; }
                if (!canAccessStudent(fields[0])) { ++bad; cout << "第" << lineNo << "行超出当前账号班级权限。\n"; continue; }
                try {
                    size_t used = 0; const double score = stod(fields[2], &used);
                    if (used != fields[2].size() || !isfinite(score) || score < 0 || score>100) { ++bad; cout << "第" << lineNo << "行成绩必须在0-100之间。\n"; continue; }
                    grades[fields[0]][fields[1]] = score; ++ok;
                }
                catch (...) { ++bad; cout << "第" << lineNo << "行成绩不是有效数字。\n"; }
            }
            saveGrades(); logAction("批量导入成绩", "成功 " + to_string(ok) + " 行，失败 " + to_string(bad) + " 行");
            cout << "导入完成：成功 " << ok << " 行，失败 " << bad << " 行。\n";
        }

        vector<string> studentsInClass(const string& classId) const {
            vector<string> ids; for (const auto& item : students)if (item.second.classId == classId)ids.push_back(item.first); return ids;
        }

        void showRanking(const string& classId, bool ascending) const {
            if (!classes.count(classId))return;
            cout << "1. 总分排名  2. 平均分排名  3. 单科排名\n";
            const int mode = readInt("排名方式：", 1, 3);
            string subjectCode;
            if (mode == 3) {
                if (subjects.empty()) { cout << "暂无科目。\n"; return; }
                for (const auto& item : subjects)cout << item.first << "  " << item.second.name << "\n";
                subjectCode = ask("科目代码："); if (!subjects.count(subjectCode)) { cout << "科目不存在。\n"; return; }
            }
            struct Row { string id; double value; }; vector<Row> rows;
            for (const string& id : studentsInClass(classId)) {
                const auto gradeIt = grades.find(id);
                double value = mode == 1 ? totalFor(id) : (mode == 2 ? averageFor(id) : (gradeIt != grades.end() && gradeIt->second.count(subjectCode) ? gradeIt->second.at(subjectCode) : -1));
                if (mode == 3 && value < 0)continue; rows.push_back({ id,value });
            }
            sort(rows.begin(), rows.end(), [ascending](const Row& a, const Row& b) {return ascending ? a.value<b.value : a.value>b.value; });
            cout << "\n排名\t学号\t姓名\t" << (mode == 1 ? "總分" : mode == 2 ? "平均分" : subjects.at(subjectCode).name) << "\n";
            for (size_t i = 0; i < rows.size(); ++i)cout << i + 1 << "\t" << rows[i].id << "\t" << students.at(rows[i].id).name << "\t" << scoreText(rows[i].value) << "\n";
            if (rows.empty())cout << "暂无可排名成绩。\n";
        }

        string statisticsText(const string& classId) const {
            ostringstream out;
            if (!classes.count(classId))return "班级不存在。\n";
            const auto ids = studentsInClass(classId);
            out << "班级学情统计：" << classes.at(classId).name << "（" << classId << "）\n学生人数：" << ids.size() << "\n";
            for (const auto& subjectItem : subjects) {
                const string& code = subjectItem.first; const Subject& sub = subjectItem.second;
                vector<double> values;
                for (const auto& id : ids) { auto it = grades.find(id); if (it != grades.end() && it->second.count(code))values.push_back(it->second.at(code)); }
                out << "\n科目：" << sub.name << "（" << code << "）\n已录入人数：" << values.size() << "\n";
                if (values.empty()) { out << "平均分：暂无  最高分：暂无  最低分：暂无  及格率：暂无\n"; continue; }
                const auto mm = minmax_element(values.begin(), values.end());
                const int pass = static_cast<int>(count_if(values.begin(), values.end(), [](double x) {return x >= 60; }));
                out << "平均分：" << fixed << setprecision(2) << accumulate(values.begin(), values.end(), 0.0) / values.size()
                    << "  最高分：" << *mm.second << "  最低分：" << *mm.first << "\n及格人数：" << pass << "  不及格人数：" << values.size() - pass
                    << "  及格率：" << fixed << setprecision(1) << 100.0 * pass / values.size() << "%\n";
            }
            return out.str();
        }

        void showStatsAndCharts(const string& classId) {
            const string report = statisticsText(classId); cout << "\n" << report;
            const auto ids = studentsInClass(classId); int pass = 0, fail = 0; array<int, 5> bins{};
            for (const auto& id : ids) {
                auto it = grades.find(id); if (it == grades.end())continue; for (const auto& item : it->second) {
                    const double score = item.second;
                    if (score >= 60)++pass; else ++fail;
                    int b = score < 60 ? 0 : (score < 70 ? 1 : (score < 80 ? 2 : (score < 90 ? 3 : 4))); ++bins[static_cast<size_t>(b)];
                }
            }
            const int total = pass + fail;
            cout << "\n成绩分布饼图（全科已录入成绩，P=及格，F=不及格）\n";
            if (total) {
                const double pi = acos(-1.0), passAngle = 2.0 * pi * pass / total;
                for (int row = 0; row <= 16; ++row) {
                    for (int col = 0; col <= 32; ++col) {
                        const double x = (col - 16) / 8.0, y = (8 - row) / 8.0;
                        if (x * x + y * y > 1.0) { cout << ' '; continue; }
                        double angle = atan2(y, x); if (angle < 0)angle += 2.0 * pi;
                        cout << (angle < passAngle ? 'P' : 'F');
                    }
                    cout << "\n";
                }
            }
            else cout << "暂无成绩，无法绘图。\n";
            cout << "及格：" << pass << "（" << (total ? scoreText(100.0 * pass / total) : "0.0") << "%）  不及格：" << fail
                << "（" << (total ? scoreText(100.0 * fail / total) : "0.0") << "%）\n";
            cout << "\n分数段柱状图（每个 # 代表一条成绩，最多显示50个）\n";
            const array<string, 5> labels = { "0-59","60-69","70-79","80-89","90-100" };
            for (size_t i = 0; i < bins.size(); ++i)cout << left << setw(8) << labels[i] << string(static_cast<size_t>(min(50, bins[i])), '#') << " " << bins[i] << "\n";
            ofstream out((root / "statistics.txt").str().c_str(), ios::binary | ios::app);
            if (out)out << "\n==== " << nowText() << " ====\n" << report;
            logAction("查看班级统计", classId);
        }

        double gpaFor(const string& id) const {
            auto it = grades.find(id); if (it == grades.end())return 0;
            double weighted = 0, credits = 0;
            for (const auto& item : it->second) {
                auto sub = subjects.find(item.first); const double score = item.second; const double c = sub == subjects.end() ? 1.0 : sub->second.credits;
                const double point = score >= 90 ? 4.0 : (score >= 85 ? 3.7 : (score >= 82 ? 3.3 : (score >= 78 ? 3.0 : (score >= 75 ? 2.7 : (score >= 72 ? 2.3 : (score >= 68 ? 2.0 : (score >= 64 ? 1.5 : (score >= 60 ? 1.0 : 0.0))))))));
                weighted += point * c; credits += c;
            }
            return credits ? weighted / credits : 0;
        }

        void studentAcademicStats(const string& id) const {
            if (!students.count(id))return;
            const string classId = students.at(id).classId;
            cout << "绩点（按科目学分加权）：" << fixed << setprecision(2) << gpaFor(id) << "\n";
            vector<pair<string, double>> totalRows, avgRows;
            for (const auto& other : studentsInClass(classId)) { totalRows.push_back({ other,totalFor(other) }); avgRows.push_back({ other,averageFor(other) }); }
            auto rankOf = [](vector<pair<string, double>> rows, const string& target) {sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) {return a.second > b.second; }); for (size_t i = 0; i < rows.size(); ++i)if (rows[i].first == target)return static_cast<int>(i + 1); return 0; };
            cout << "班级总分排名：" << rankOf(totalRows, id) << " / " << totalRows.size() << "\n班级平均分排名：" << rankOf(avgRows, id) << " / " << avgRows.size() << "\n";
            auto it = grades.find(id);
            if (it != grades.end())for (const auto& item : it->second) {
                const string& code = item.first;
                vector<pair<string, double>> rows;
                for (const auto& other : studentsInClass(classId)) { auto g = grades.find(other); if (g != grades.end() && g->second.count(code))rows.push_back({ other,g->second.at(code) }); }
                cout << (subjects.count(code) ? subjects.at(code).name : code) << "排名：" << rankOf(rows, id) << " / " << rows.size() << "\n";
            }
        }

        fs::path exportFile(const string& prefix) {
            const fs::path dir = root / "exports"; fs::create_directories(dir);
            string safe = prefix;
            for (char& c : safe)if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '\"' || c == '<' || c == '>' || c == '|')c = '_';
            fs::path file = dir / fs::u8path(safe + "_" + fileStamp() + ".txt");
            while (fs::exists(file))file = dir / fs::u8path(safe + "_" + fileStamp() + ".txt");
            return file;
        }

        void exportClassStudents(const string& classId) {
            const auto file = exportFile("students_" + classId); ofstream out(file.str().c_str(), ios::binary);
            out << "学号\t姓名\t性别\t年级\t班级\t联系方式\n";
            for (const auto& item : students)if (item.second.classId == classId) { const Student& s = item.second; out << s.id << '\t' << s.name << '\t' << s.gender << '\t' << s.grade << '\t' << classes.at(classId).name << '\t' << s.contact << '\n'; }
            logAction("导出学生信息", file.str()); cout << "已导出：" << file.str() << "\n";
        }

        void exportClassGrades(const string& classId) {
            const auto file = exportFile("grades_" + classId); ofstream out(file.str().c_str(), ios::binary);
            out << "学号\t姓名\t科目代码\t科目名称\t成绩\t总分\t平均分\n";
            for (const auto& id : studentsInClass(classId)) {
                auto it = grades.find(id); if (it == grades.end())continue;
                for (const auto& item : it->second)out << id << '\t' << students.at(id).name << '\t' << item.first << '\t' << (subjects.count(item.first) ? subjects.at(item.first).name : item.first) << '\t' << item.second << '\t' << totalFor(id) << '\t' << averageFor(id) << '\n';
            }
            logAction("导出全科成绩单", file.str()); cout << "已导出：" << file.str() << "\n";
        }

        void exportRanking(const string& classId) {
            vector<string> ids = studentsInClass(classId); sort(ids.begin(), ids.end(), [&](const string& a, const string& b) {return totalFor(a) > totalFor(b); });
            const auto file = exportFile("ranking_" + classId); ofstream out(file.str().c_str(), ios::binary); out << "排名\t学号\t姓名\t总分\t平均分\n";
            for (size_t i = 0; i < ids.size(); ++i)out << i + 1 << '\t' << ids[i] << '\t' << students.at(ids[i]).name << '\t' << totalFor(ids[i]) << '\t' << averageFor(ids[i]) << '\n';
            logAction("导出排名表", file.str()); cout << "已导出：" << file.str() << "\n";
        }

        void exportStats(const string& classId) {
            const auto file = exportFile("stats_" + classId); ofstream out(file.str().c_str(), ios::binary); out << statisticsText(classId);
            logAction("导出统计报表", file.str()); cout << "已导出：" << file.str() << "\n";
        }

        void exportStudentReport(const string& id, const string& subjectFilter = "") {
            const auto& s = students.at(id); const auto file = exportFile("personal_grades_" + id); ofstream out(file.str().c_str(), ios::binary);
            out << "学号：" << s.id << "\n姓名：" << s.name << "\n性别：" << s.gender << "\n年级：" << s.grade << "\n班级：" << (classes.count(s.classId) ? classes.at(s.classId).name : s.classId) << "\n联系方式：" << s.contact << "\n\n科目\t成绩\n";
            auto it = grades.find(id); if (it != grades.end())for (const auto& item : it->second)if (subjectFilter.empty() || item.first == subjectFilter)out << (subjects.count(item.first) ? subjects.at(item.first).name : item.first) << '\t' << item.second << '\n';
            out << "\n总分：" << totalFor(id) << "\n平均分：" << averageFor(id) << "\n绩点：" << fixed << setprecision(2) << gpaFor(id) << "\n";
            logAction("导出个人成绩报表", file.str()); cout << "已导出：" << file.str() << "\n";
        }

        void exportLogs() {
            const auto file = exportFile("logs"); ofstream out(file.str().c_str(), ios::binary); out << "时间\t账号\t身份\t操作\t详情\n";
            for (const auto& l : logs)out << l.time << '\t' << l.username << '\t' << l.role << '\t' << l.action << '\t' << l.detail << '\n';
            logAction("导出操作日志", file.str()); cout << "已导出：" << file.str() << "\n";
        }

        // ==================== 登录记录（S1）====================
        // viewLogs：查看操作日志，支持关键词检索。
        // ownOnly 参数实现角色隔离：
        //   true  -> 学生菜单调用，只显示 username 等于自己、且操作以「登录」开头的记录，
        //            即学生只能看自己的登录/登录失败历史，看不到别人也看不到成绩等敏感操作；
        //   false -> 管理员调用，可查看全部日志（含登录、账号管理、清空等）。
        void viewLogs(bool ownOnly) const {
            const string query = ask("检索关键词（留空查看全部）：");
            int shown = 0;
            cout << "时间\t账号\t身份\t操作\t详情\n";
            for (const auto& l : logs) {
                if (ownOnly && l.username != currentUser)continue;
                if (ownOnly && l.action.find("登录") != 0)continue;
                const string all = l.time + " " + l.username + " " + l.role + " " + l.action + " " + l.detail;
                if (!query.empty() && all.find(query) == string::npos)continue;
                cout << l.time << "\t" << l.username << "\t" << l.role << "\t" << l.action << "\t" << l.detail << "\n"; ++shown;
            }
            if (!shown)cout << "没有匹配记录。\n";
        }

        void clearLogs() {
            if (!confirm("清空全部操作日志？此操作不可撤销。"))return;
            logs.clear(); saveLogs(); logAction("清空操作日志", "管理员执行"); cout << "日志已清空。\n";
        }

        void backupData() {
            const fs::path backupRoot = root / "backups"; fs::create_directories(backupRoot);
            fs::path dir = backupRoot / fileStamp(); while (fs::exists(dir))dir = backupRoot / fileStamp(); fs::create_directories(dir);
            const array<string, 7> files = { "accounts.txt","students.txt","classes.txt","subjects.txt","grades.txt","logs.txt","statistics.txt" };
            for (const auto& name : files) { const auto source = root / name; if (fs::exists(source))fs::copy_file(source, dir / name, fs::copy_options::overwrite_existing); }
            logAction("创建数据备份", dir.str()); cout << "备份完成：" << dir.str() << "\n";
        }

        void restoreData() {
            const fs::path base = root / "backups"; vector<fs::path> dirs;
            if (fs::exists(base))for (const auto& entry : fs::directory_iterator(base))if (entry.is_directory())dirs.push_back(entry.getPath());
            sort(dirs.begin(), dirs.end());
            if (dirs.empty()) { cout << "暂无可恢复的备份。\n"; return; }
            for (size_t i = 0; i < dirs.size(); ++i)cout << i + 1 << ". " << dirs[i].filename().str() << "\n";
            const int pick = readInt("选择备份序号：", 1, static_cast<int>(dirs.size()));
            const auto chosen = dirs[static_cast<size_t>(pick - 1)];
            if (!confirm("恢复会覆盖当前数据，继续前将自动备份现状。确认恢复？"))return;
            const fs::path before = root / "backups" / ("before_restore_" + fileStamp()); fs::create_directories(before);
            const array<string, 7> files = { "accounts.txt","students.txt","classes.txt","subjects.txt","grades.txt","logs.txt","statistics.txt" };
            for (const auto& name : files) { const auto current = root / name; if (fs::exists(current))fs::copy_file(current, before / name, fs::copy_options::overwrite_existing); }
            for (const auto& name : files) { const auto source = chosen / name; const auto target = root / name; if (fs::exists(source))fs::copy_file(source, target, fs::copy_options::overwrite_existing); else if (fs::exists(target))fs::remove(target); }
            accounts.clear(); students.clear(); classes.clear(); subjects.clear(); grades.clear(); logs.clear(); load();
            logAction("恢复数据备份", chosen.str()); cout << "数据已恢复。\n";
        }

        void searchStudents(const string& classId) const {
            const string keyword = ask("输入学号、姓名、性别或联系方式关键词：");
            bool any = false;
            for (const auto& item : students)if (item.second.classId == classId) {
                const Student& s = item.second; const string text = item.first + " " + s.name + " " + s.gender + " " + s.contact;
                if (text.find(keyword) != string::npos) { showStudent(s, false); any = true; }
            }
            if (!any)cout << "没有匹配学生。\n";
        }

        void studentManagement(bool admin) {
            while (true) {
                cout << "\n学生信息：1. 列表  2. 模糊检索  3. 修改信息" << (admin ? "  4. 新增档案  5. 删除档案" : "") << "  0. 返回\n";
                const int max = admin ? 5 : 3; const int c = readInt("选择：", 0, max); if (c == 0)return;
                string classId;
                if (c != 4 && c != 5) {
                    if (admin)classId = chooseAnyClass(); else classId = chooseClass();
                    if (classId.empty())continue;
                }
                if (c == 1) { listStudents(classId, true); logAction("查询学生列表", classId); }
                else if (c == 2) { searchStudents(classId); logAction("检索学生信息", classId); }
                else if (c == 3) { listStudents(classId); logAction("查询学生列表", classId); const string id = ask("要修改的学号："); if (students.count(id) && students[id].classId == classId)editStudent(id, admin); else cout << "学号不属于该班。\n"; }
                else if (c == 4)addStudent(); else if (c == 5)deleteStudent();
            }
        }

        void classManagement() {
            while (true) {
                cout << "\n班级管理：1. 列表  2. 新增  3. 修改/分配班主任  4. 删除  0. 返回\n";
                const int c = readInt("选择：", 0, 4); if (c == 0)return;
                if (c == 1) { listClasses(); logAction("查询班级列表"); }
                else if (c == 2)addClass(); else if (c == 3)editClass(); else deleteClass();
            }
        }

        void subjectManagement() {
            while (true) {
                cout << "\n科目管理：1. 列表  2. 新增  3. 修改  4. 删除  0. 返回\n";
                const int c = readInt("选择：", 0, 4); if (c == 0)return;
                if (c == 1) { for (const auto& item : subjects)cout << item.first << "\t" << item.second.name << "\t" << item.second.credits << " 学分\n"; if (subjects.empty())cout << "暂无科目。\n"; logAction("查询科目列表"); }
                else if (c == 2)addSubject(); else if (c == 3)editSubject(); else deleteSubject();
            }
        }

        // accountManagement：管理员专属的账号管理子菜单，只由 adminMenu 的选项 1 进入。
        // 学生/教师菜单没有这个入口，构成菜单层的角色隔离；选项 3 内含 C1 的解锁功能。
        void accountManagement() {
            while (true) {
                cout << "\n账号管理：1. 列表  2. 新增账号  3. 重置/禁用/删除/解锁账号  4. 批量导入/批量禁用删除  5. 重置所有账号密码  0. 返回\n";
                const int c = readInt("选择：", 0, 5); if (c == 0)return;
                if (c == 1) { accountList(); logAction("查询账号列表"); }
                else if (c == 2)addAccount(); else if (c == 3)manageAccount();
                else if (c == 4) { cout << "1. 批量导入账号  2. 批量禁用或删除账号\n"; const int d = readInt("选择：", 1, 2); if (d == 1)batchImportAccounts(); else batchDisableOrDeleteAccounts(); }
                else resetAllPasswords();
            }
        }

        void gradeManagement(bool admin) {
            string classId = admin ? chooseAnyClass() : chooseClass(); if (classId.empty())return;
            while (true) {
                cout << "\n成绩管理（" << classes.at(classId).name << "）：1. 查看学生成绩  2. 录入/修改成绩  3. 批量导入" << (admin ? "  4. 删除成绩" : "") << "  0. 返回\n";
                const int c = readInt("选择：", 0, admin ? 4 : 3); if (c == 0)return;
                if (c == 1) { listStudents(classId, true); logAction("查询班级成绩", classId); }
                else if (c == 2) { listStudents(classId); logAction("查询学生列表", classId); const string id = ask("学号："); if (students.count(id) && students[id].classId == classId)recordGrade(id); else cout << "学号不属于该班。\n"; }
                else if (c == 3)importScores(); else deleteGrade();
            }
        }

        void rankingMenu() {
            const string classId = chooseClass(); if (classId.empty())return;
            bool ascending = false;
            while (true) {
                cout << "\n排名方向：当前" << (ascending ? "升序（低到高）" : "降序（高到低）") << "。1. 查看排名  2. 切换方向  0. 返回\n";
                const int c = readInt("选择：", 0, 2); if (c == 0)return;
                if (c == 1) { showRanking(classId, ascending); logAction("查询排名", classId + (ascending ? " 升序" : " 降序")); }
                else ascending = !ascending;
            }
        }

        void exportMenu(bool admin) {
            string classId;
            if (admin)classId = chooseAnyClass(); else classId = chooseClass();
            if (classId.empty())return;
            while (true) {
                cout << "\n导出：1. 学生信息  2. 全科成绩单  3. 总分排名表  4. 统计报表" << (admin ? "  5. 操作日志" : "") << "  0. 返回\n";
                const int c = readInt("选择：", 0, admin ? 5 : 4); if (c == 0)return;
                if (c == 1)exportClassStudents(classId); else if (c == 2)exportClassGrades(classId); else if (c == 3)exportRanking(classId); else if (c == 4)exportStats(classId); else exportLogs();
            }
        }

        void showOwnGrades() {
            auto* a = me(); if (!a || !students.count(a->studentId)) { cout << "该账号尚未关联有效学生档案。\n"; return; }
            showStudent(students.at(a->studentId), true); logAction("查询个人成绩", a->studentId);
        }

        void studentExport() {
            auto* a = me(); if (!a || !students.count(a->studentId)) { cout << "该账号尚未关联有效学生档案。\n"; return; }
            const string id = a->studentId;
            if (confirm("导出全部个人成绩？选择 n 可按单科导出。"))exportStudentReport(id);
            else {
                for (const auto& item : subjects)cout << item.first << "  " << item.second.name << "\n";
                const string code = ask("科目代码："); if (!subjects.count(code)) { cout << "科目不存在。\n"; return; }exportStudentReport(id, code);
            }
        }

        // ==================== 登录（S1/T1 + C1 核心）====================
        // login：整个认证入口，串起账号校验、三次失败锁定和角色分流。
        // 流程：查账号 -> 启用状态 -> 锁定状态 -> 密码校验 -> 按角色进菜单。
        // 一个关键技巧：进入函数先把 currentUser 清空，写「登录失败」日志时 username 记为「未登录」，
        //   失败详情里再带上被尝试的账号；校验通过或返回前再恢复 old。
        //   这样日志既能追溯尝试，又不会在失败时误把权限赋给尝试者。
        void login() {
            const string username = ask("账号："); const string password = ask("密码：");
            auto it = accounts.find(username);
            const string old = currentUser; currentUser = "";
            // 账号不存在：给出与其他失败相同的提示，避免暴露「账号是否存在」。
            if (it == accounts.end()) {
                logAction("登录失败", username + "（账号不存在）"); currentUser = old; cout << "账号、密码错误或账号已禁用。\n"; return;
            }
            Account& a = it->second;
            // 被管理员禁用的账号直接拒绝，不计入失败次数。
            if (!a.enabled) {
                logAction("登录失败", username + "（账号已禁用）"); currentUser = old; cout << "账号、密码错误或账号已禁用。\n"; return;
            }
            // C1：已锁定的账号，即使密码正确也拒绝，提示联系管理员解锁。
            if (a.locked) {
                logAction("登录失败", username + "（账号已锁定）"); currentUser = old;
                cout << "账号已锁定，请联系管理员解锁或重置密码。\n"; return;
            }
            // 密码错误：累加失败次数，第 3 次触发锁定。
            if (passwordDigest(a.salt, password) != a.digest) {
                ++a.failedAttempts;                       // 失败次数 +1
                const bool justLocked = a.failedAttempts >= 3;  // 达到 3 次即为本次刚刚锁定
                if (justLocked) a.locked = true;          // 置锁定标记
                saveAccounts();                           // 立即落盘：重启后无法绕过锁定
                logAction("登录失败", username + "（第 " + to_string(a.failedAttempts) + " 次失败" + (justLocked ? "，账号已锁定" : "") + "）");
                currentUser = old;                        // 恢复登录前的用户状态
                cout << (justLocked ? "连续 3 次登录失败，账号已锁定，请联系管理员。"
                                    : "账号或密码错误，还可尝试 " + to_string(3 - a.failedAttempts) + " 次。") << "\n";
                return;
            }
            // 密码正确：清零失败次数与锁定标记（成功登录即解除计数，但不改密码）。
            const bool hadFailures = a.failedAttempts != 0;
            a.failedAttempts = 0;
            a.locked = false;
            if (hadFailures) saveAccounts();              // 只有确实改过计数才写盘，减少无谓 IO
            currentUser = username; logAction("登录成功", roleName(a.role));
            cout << "欢迎，" << username << "（" << roleName(a.role) << "）。\n";
            // 角色菜单分流：管理员进全功能菜单，教师进本班菜单，学生进只读菜单（A2 菜单层隔离）。
            if (a.role == Role::Admin)adminMenu();
            else if (a.role == Role::Teacher)teacherMenu();
            else studentMenu();
            logAction("退出登录"); currentUser = "";       // 退出时清空当前用户，防止会话残留
        }

        // ==================== 角色菜单（A2 菜单层隔离）====================
        // adminMenu：管理员拥有全部 11 项功能。
        // 选项 1 账号管理（含 C1 解锁）、选项 9 日志（可查看全部/导出/清空）、选项 11 修改密码，
        // 都属于彭子轩负责的入口；其余为其他成员模块。选 0 退出登录回到主界面。
        void adminMenu() {
            while (true) {
                cout << "\n=== 超级管理员 ===\n1. 账号管理\n2. 班级管理\n3. 学生档案管理\n4. 科目管理\n5. 成绩管理\n6. 排名\n7. 统计与图表\n8. 批量导入/数据导出\n9. 操作日志\n10. 数据备份/恢复\n11. 修改密码\n0. 退出登录\n";
                const int c = readInt("选择：", 0, 11); if (c == 0)return;
                if (c == 1)accountManagement(); else if (c == 2)classManagement(); else if (c == 3)studentManagement(true); else if (c == 4)subjectManagement();
                else if (c == 5)gradeManagement(true); else if (c == 6)rankingMenu(); else if (c == 7) { const string id = chooseAnyClass(); if (!id.empty())showStatsAndCharts(id); }
                else if (c == 8) { cout << "1. 批量导入成绩  2. 导出数据\n"; const int d = readInt("选择：", 1, 2); if (d == 1)importScores(); else exportMenu(true); }
                else if (c == 9) { cout << "1. 检索/查看日志  2. 导出日志  3. 清空日志\n"; const int d = readInt("选择：", 1, 3); if (d == 1)viewLogs(false); else if (d == 2)exportLogs(); else clearLogs(); }
                else if (c == 10) { cout << "1. 创建备份  2. 从备份恢复\n"; const int d = readInt("选择：", 1, 2); if (d == 1)backupData(); else restoreData(); }
                else changePassword();
            }
        }

        // teacherMenu：教师菜单，只暴露与本班教学相关的功能，没有账号管理/日志入口。
        // 这里所有涉及班级/学生的数据操作，服务层都会经 classIdsInScope / canAccessStudent 过滤，
        // 保证教师看不到也改不了外班数据。选项 7 修改密码属于用户模块。
        void teacherMenu() {
            while (true) {
                cout << "\n=== 教师/班主任 ===\n1. 学生信息管理\n2. 成绩录入与修改\n3. 排名管理\n4. 班级统计与图表\n5. 批量导入成绩\n6. 导出班级数据\n7. 修改密码\n0. 退出登录\n";
                const int c = readInt("选择：", 0, 7); if (c == 0)return;
                if (c == 1)studentManagement(false); else if (c == 2)gradeManagement(false); else if (c == 3)rankingMenu();
                else if (c == 4) { const string id = chooseClass(); if (!id.empty())showStatsAndCharts(id); }
                else if (c == 5)importScores(); else if (c == 6)exportMenu(false); else changePassword();
            }
        }

        // studentMenu：学生菜单，只读为主，没有任何管理入口。
        // 选项 4 查看个人登录记录（viewLogs(true) 只看自己）和选项 5 修改密码属于用户模块；
        // 学生能访问的数据范围由 canAccessStudent 限制为「仅本人」，无法查看他人档案。
        void studentMenu() {
            while (true) {
                cout << "\n=== 学生 ===\n1. 查看个人信息与成绩\n2. 查看学业统计与排名\n3. 导出个人成绩报表\n4. 查看个人登录记录\n5. 修改密码\n0. 退出登录\n";
                const int c = readInt("选择：", 0, 5); if (c == 0)return;
                auto* a = me();
                if (c == 1)showOwnGrades();
                else if (c == 2) { if (a && students.count(a->studentId)) { studentAcademicStats(a->studentId); logAction("查询个人学业统计", a->studentId); } else cout << "该账号尚未关联学生档案。\n"; }
                else if (c == 3)studentExport(); else if (c == 4)viewLogs(true); else changePassword();
            }
        }

    public:
        GradeSystem() { load(); }
        int run() {
            cout << "====================================\n      学 生 成 绩 管 理 系 统\n====================================\n";
            while (true) { cout << "\n1. 登录\n0. 退出\n"; const int c = readInt("选择：", 0, 1); if (c == 0)break; login(); }
            cout << "数据已保存在：" << root.str() << "\n再见。\n";
            return 0;
        }
    };

} // namespace

int main() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif
    ios::sync_with_stdio(false);
    cin.tie(nullptr);
    try {
        GradeSystem app;
        return app.run();
    }
    catch (const exception& e) {
        cerr << "系统遇到错误：" << e.what() << "\n";
        return 1;
    }
}
