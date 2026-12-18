/*
 * DataStore.cpp —— 文本数据仓库的实现
 *
 * 职责：
 *   1. 启动时判断是否需要生成演示数据（loadOrCreate）；
 *   2. 从 data/*.txt 读取六张核心表（load + loadUsers/loadStudents/...）；
 *   3. 校验字段、范围、重复 id 和跨表引用关系（validate）；
 *   4. 把内存中的六张表写回文本文件（save）。
 *
 * 数据文件采用“一行一条记录、字段用 | 分隔、# 开头为说明/注释”的格式。
 * xxxLines_ 保存每个 id 或每条成绩在源文件中的行号，校验出错时可以定位到
 * “文件 + 行号 + 原因”。
 *
 * 阅读顺序建议：
 *   loadOrCreate -> load -> loadXxx -> validate -> save。
 */

#include "sms/storage/DataStore.hpp"

#include "sms/PasswordHasher.hpp"

#include <cctype>
#include <cmath>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace sms {
namespace {

// 去掉字段两端的空白；读取文本表时先 trim，可以容忍行尾空格或 CRLF。
std::string trim(const std::string& text) {
    std::size_t begin = 0;
    while (begin < text.size() && std::isspace(static_cast<unsigned char>(text[begin]))) ++begin;
    std::size_t end = text.size();
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1]))) --end;
    return text.substr(begin, end - begin);
}

// 按分隔符切分一行，并对每一列做 trim；结果中会保留空字段，便于发现缺失列。
std::vector<std::string> split(const std::string& line, char delimiter) {
    std::vector<std::string> fields;
    std::size_t start = 0;
    while (true) {
        const std::size_t pos = line.find(delimiter, start);
        if (pos == std::string::npos) {
            fields.push_back(trim(line.substr(start)));
            break;
        }
        fields.push_back(trim(line.substr(start, pos - start)));
        start = pos + 1;
    }
    return fields;
}

// 兼容 1/0 与 true/false，大小写不敏感；非法值返回 false。
bool parseBool(const std::string& text, bool& value) {
    std::string lower = text;
    for (char& ch : lower) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    if (lower == "1" || lower == "true") {
        value = true;
        return true;
    }
    if (lower == "0" || lower == "false") {
        value = false;
        return true;
    }
    return false;
}

// 只接受 student/teacher/admin 三种角色编码，其他值返回 false 交给调用方报错。
bool parseRole(const std::string& text, Role& role) {
    if (text == "student") {
        role = Role::Student;
        return true;
    }
    if (text == "teacher") {
        role = Role::Teacher;
        return true;
    }
    if (text == "admin") {
        role = Role::Admin;
        return true;
    }
    return false;
}

// 要求整个字段都能被解析成整数，避免 std::stoi 只读取前缀（例如 "12abc"）。
bool parseIntStrict(const std::string& text, int& value) {
    try {
        std::size_t consumed = 0;
        value = std::stoi(text, &consumed);
        return consumed == text.size();
    } catch (const std::exception&) {
        return false;
    }
}

// 严格解析小数并检查 finite，拦截 "abc"、"12abc"、NaN、Inf 等非法数值。
bool parseDoubleStrict(const std::string& text, double& value) {
    try {
        std::size_t consumed = 0;
        value = std::stod(text, &consumed);
        return consumed == text.size() && std::isfinite(value);
    } catch (const std::exception&) {
        return false;
    }
}

// 六张核心表的文件名；loadOrCreate 用它们判断数据目录是否为空。
const std::vector<std::string>& coreDataFileNames() {
    static const std::vector<std::string> files = {
        "users.txt", "students.txt", "teachers.txt", "classes.txt", "courses.txt", "grades.txt",
    };
    return files;
}

// 把 id 或行号格式化成“文件名 第 N 行”，用于启动校验和保存校验的错误提示。
std::string lineLabel(const char* file, const std::map<std::string, std::size_t>& lines,
                      const std::string& id) {
    const auto it = lines.find(id);
    if (it != lines.end()) {
        return std::string(file) + " 第 " + std::to_string(it->second) + " 行";
    }
    return file;
}

std::string lineLabel(const char* file, std::size_t line) {
    return std::string(file) + " 第 " + std::to_string(line) + " 行";
}

} // namespace

// 只记录数据目录；真正的读取和校验由 loadOrCreate()/load() 完成。
DataStore::DataStore(std::filesystem::path dataDir) : dataDir_(std::move(dataDir)) {}

/*
 * 启动入口：先创建目录，再判断是“首启空库”还是“已有数据”。
 *
 * 判断规则：
 *   - 没有任何核心数据文件：空库，生成演示数据；
 *   - users.txt 不存在但其他核心文件存在：拒绝生成演示数据，避免覆盖已有数据；
 *   - 其余情况：读取现有数据并做 C3 启动校验。
 */
bool DataStore::loadOrCreate(std::string& error) {
    std::error_code ec;
    std::filesystem::create_directories(dataDir_, ec);
    if (ec) {
        error = "无法创建数据目录 " + dataDir_.string() + "：" + ec.message();
        return false;
    }

    // users.txt 可视为数据是否已经初始化过的标志。
    const bool hasUsers = std::filesystem::exists(dataDir_ / "users.txt", ec);
    if (ec) {
        error = "无法检查数据文件 users.txt：" + ec.message();
        return false;
    }
    if (!hasUsers) {
        for (const auto& name : coreDataFileNames()) {
            if (name == "users.txt") continue;
            ec.clear();
            const bool exists = std::filesystem::exists(dataDir_ / name, ec);
            if (ec) {
                error = "无法检查数据文件 " + name + "：" + ec.message();
                return false;
            }
            if (exists) {
                error = "数据目录缺少 users.txt，但存在其他数据文件；"
                        "为避免覆盖已有数据，已拒绝自动生成演示数据：" + dataDir_.string();
                return false;
            }
        }
        // 空库：在内存中生成演示数据并写盘，随后继续走正常加载流程。
        seedDemoData();
        if (!save(error)) return false;
    }

    return load(error);
}

/*
 * 重新读取六张核心表，最后统一校验。
 *
 * 先清空所有容器和行号记录，避免上一次加载的数据或加载失败时的残留混入本次结果。
 * 单表读取只检查本表语法；跨表引用关系留到 validate() 中处理，此时六张表已全部读入。
 */
bool DataStore::load(std::string& error) {
    users_.clear();
    students_.clear();
    teachers_.clear();
    classes_.clear();
    courses_.clear();
    grades_.clear();
    userLines_.clear();
    studentLines_.clear();
    teacherLines_.clear();
    classLines_.clear();
    courseLines_.clear();
    gradeLines_.clear();

    if (!loadUsers(error) || !loadStudents(error) || !loadTeachers(error)
        || !loadClasses(error) || !loadCourses(error) || !loadGrades(error)) {
        return false;
    }
    return validate(error);
}

/*
 * 数据一致性校验（C3）。
 * 启动和保存前都会调用，因此这里的检查不能依赖界面输入已经做过校验。
 */
bool DataStore::validate(std::string& error) const {
    // 1) 教师管理的班级与班级班主任必须是双向一致的关系。
    for (const auto& [id, teacher] : teachers_) {
        if (teacher.managedClassId().empty()) continue;
        const auto classIt = classes_.find(teacher.managedClassId());
        if (classIt == classes_.end()) {
            error = lineLabel("teachers.txt", teacherLines_, id) + "：教师 " + id
                    + " 管理的班级 " + teacher.managedClassId() + " 不存在";
            return false;
        }
        if (classIt->second.headTeacherId != id) {
            error = lineLabel("teachers.txt", teacherLines_, id) + "：班级 " + teacher.managedClassId()
                    + " 的班主任是 " + classIt->second.headTeacherId + "，与教师管理关系不一致";
            return false;
        }
    }
    for (const auto& [id, item] : classes_) {
        if (item.headTeacherId.empty()) continue;
        const auto teacherIt = teachers_.find(item.headTeacherId);
        if (teacherIt == teachers_.end()) {
            error = lineLabel("classes.txt", classLines_, id) + "：班级 " + id + " 的班主任 "
                    + item.headTeacherId + " 不存在";
            return false;
        }
        if (teacherIt->second.managedClassId() != id) {
            error = lineLabel("classes.txt", classLines_, id) + "：班主任 " + item.headTeacherId
                    + " 管理的班级不是 " + id;
            return false;
        }
    }

    // 2) 每个学生必须属于一个已经存在的班级。
    for (const auto& [id, student] : students_) {
        if (!classes_.count(student.classId())) {
            error = lineLabel("students.txt", studentLines_, id) + "：学生 " + id + " 的班级 "
                    + student.classId() + " 不存在";
            return false;
        }
    }

    // 3) 学生/教师档案必须与同 id 的账号一一对应，账号角色必须匹配。
    for (const auto& [id, student] : students_) {
        const auto it = users_.find(id);
        if (it == users_.end() || it->second.role() != Role::Student) {
            error = lineLabel("students.txt", studentLines_, id) + "：学生 " + id
                    + " 缺少对应学生账号或账号角色不符";
            return false;
        }
    }
    for (const auto& [id, teacher] : teachers_) {
        const auto it = users_.find(id);
        if (it == users_.end() || it->second.role() != Role::Teacher) {
            error = lineLabel("teachers.txt", teacherLines_, id) + "：教师 " + id
                    + " 缺少对应教师账号或账号角色不符";
            return false;
        }
    }
    // 4) 账号自身字段合法性：失败次数不能为负；学生/教师账号必须有对应档案。
    for (const auto& [id, user] : users_) {
        if (user.failedAttempts() < 0) {
            error = lineLabel("users.txt", userLines_, id) + "：账号 " + id + " 的失败登录次数不能为负数";
            return false;
        }
        if (user.role() == Role::Student && !students_.count(id)) {
            error = lineLabel("users.txt", userLines_, id) + "：学生账号 " + id + " 缺少学生档案";
            return false;
        }
        if (user.role() == Role::Teacher && !teachers_.count(id)) {
            error = lineLabel("users.txt", userLines_, id) + "：教师账号 " + id + " 缺少教师档案";
            return false;
        }
    }

    // 5) 课程学分必须大于 0。
    for (const auto& [id, course] : courses_) {
        if (!(course.credit > 0.0)) {
            error = lineLabel("courses.txt", courseLines_, id) + "：课程 " + id + " 的学分必须大于 0";
            return false;
        }
    }

    // 6) 成绩：范围、学生/课程引用，以及同一学生同一课程不能重复。
    // seenGrades 用 (studentId, courseId) 作为键，记录第一次出现的下标，用于查重。
    std::map<std::pair<std::string, std::string>, std::size_t> seenGrades;
    for (std::size_t i = 0; i < grades_.size(); ++i) {
        const auto& grade = grades_[i];
        // gradeLines_ 与 grades_ 按下标一一对应；如果行号缺失就退化为只写文件名。
        const std::string where = i < gradeLines_.size() ? lineLabel("grades.txt", gradeLines_[i])
                                                         : std::string("grades.txt");
        if (!std::isfinite(grade.score) || grade.score < 0.0 || grade.score > 100.0) {
            error = where + "：成绩 " + grade.studentId + "/" + grade.courseId + " 不在 0～100 范围内";
            return false;
        }
        if (!students_.count(grade.studentId)) {
            error = where + "：成绩引用的学生 " + grade.studentId + " 不存在";
            return false;
        }
        if (!courses_.count(grade.courseId)) {
            error = where + "：成绩引用的课程 " + grade.courseId + " 不存在";
            return false;
        }
        const auto key = std::make_pair(grade.studentId, grade.courseId);
        const auto [it, inserted] = seenGrades.emplace(key, i);
        if (!inserted) {
            error = where + "：学生 " + grade.studentId + " 的课程 " + grade.courseId + " 成绩重复";
            return false;
        }
    }
    return true;
}

/*
 * 把内存中的六张表重新写回文本文件。
 *
 * 保存前先校验，保证不会把不合法的内存状态写进文件；之后按
 * users -> students -> teachers -> classes -> courses -> grades 的顺序覆盖写入。
 *
 * 注意：当前实现是逐文件覆盖，不是跨文件事务；如果中途磁盘写入失败，
 * 可能出现前面几个文件已经更新、后面文件还是旧内容的情况。
 */
bool DataStore::save(std::string& error) const {
    std::string validationError;
    if (!validate(validationError)) {
        error = "数据校验失败：" + validationError;
        return false;
    }

    std::error_code ec;
    std::filesystem::create_directories(dataDir_, ec);
    if (ec) {
        error = "无法创建数据目录 " + dataDir_.string() + "：" + ec.message();
        return false;
    }

    // users.txt：账号、密码摘要、角色、启用状态、失败次数和锁定状态。
    {
        std::ofstream out(dataDir_ / "users.txt", std::ios::binary | std::ios::trunc);
        if (!out) {
            error = "无法写入 users.txt";
            return false;
        }
        out << "# id|passwordHash|name|role|enabled|failedAttempts|locked\n";
        for (const auto& [id, user] : users_) {
            out << user.id() << '|' << user.passwordHash() << '|' << user.name() << '|'
                << roleToString(user.role()) << '|' << (user.enabled() ? 1 : 0) << '|'
                << user.failedAttempts() << '|' << (user.locked() ? 1 : 0) << '\n';
        }
        if (!out) {
            error = "写入 users.txt 失败";
            return false;
        }
    }

    // students.txt：学生档案，班级引用由 validate() 检查。
    {
        std::ofstream out(dataDir_ / "students.txt", std::ios::binary | std::ios::trunc);
        if (!out) {
            error = "无法写入 students.txt";
            return false;
        }
        out << "# id|name|gender|grade|classId|phone|email\n";
        for (const auto& [id, student] : students_) {
            out << student.id() << '|' << student.name() << '|' << student.gender() << '|'
                << student.grade() << '|' << student.classId() << '|' << student.phone() << '|'
                << student.email() << '\n';
        }
        if (!out) {
            error = "写入 students.txt 失败";
            return false;
        }
    }

    // teachers.txt：教师档案及其管理班级。
    {
        std::ofstream out(dataDir_ / "teachers.txt", std::ios::binary | std::ios::trunc);
        if (!out) {
            error = "无法写入 teachers.txt";
            return false;
        }
        out << "# id|name|gender|managedClassId|phone|email\n";
        for (const auto& [id, teacher] : teachers_) {
            out << teacher.id() << '|' << teacher.name() << '|' << teacher.gender() << '|'
                << teacher.managedClassId() << '|' << teacher.phone() << '|'
                << teacher.email() << '\n';
        }
        if (!out) {
            error = "写入 teachers.txt 失败";
            return false;
        }
    }

    // classes.txt：班级档案与班主任账号。
    {
        std::ofstream out(dataDir_ / "classes.txt", std::ios::binary | std::ios::trunc);
        if (!out) {
            error = "无法写入 classes.txt";
            return false;
        }
        out << "# id|name|grade|headTeacherId\n";
        for (const auto& [id, item] : classes_) {
            out << item.id << '|' << item.name << '|' << item.grade << '|'
                << item.headTeacherId << '\n';
        }
        if (!out) {
            error = "写入 classes.txt 失败";
            return false;
        }
    }

    // courses.txt：课程名称与学分。
    {
        std::ofstream out(dataDir_ / "courses.txt", std::ios::binary | std::ios::trunc);
        if (!out) {
            error = "无法写入 courses.txt";
            return false;
        }
        out << "# id|name|credit\n";
        for (const auto& [id, course] : courses_) {
            out << course.id << '|' << course.name << '|' << course.credit << '\n';
        }
        if (!out) {
            error = "写入 courses.txt 失败";
            return false;
        }
    }

    // grades.txt：一行一条“学生-课程-成绩”记录。
    {
        std::ofstream out(dataDir_ / "grades.txt", std::ios::binary | std::ios::trunc);
        if (!out) {
            error = "无法写入 grades.txt";
            return false;
        }
        out << "# studentId|courseId|score\n";
        for (const auto& grade : grades_) {
            out << grade.studentId << '|' << grade.courseId << '|' << grade.score << '\n';
        }
        if (!out) {
            error = "写入 grades.txt 失败";
            return false;
        }
    }

    return true;
}

/*
 * 在内存中构造一套演示数据。
 * 生成 8 个账号、5 个学生、2 个教师、2 个班级、3 门课程和 15 条成绩；
 * 只有当 loadOrCreate() 判断数据目录为空时才会调用，随后由 save() 写入文件。
 */
void DataStore::seedDemoData() {
    users_.clear();
    students_.clear();
    teachers_.clear();
    classes_.clear();
    courses_.clear();
    grades_.clear();
    userLines_.clear();
    studentLines_.clear();
    teacherLines_.clear();
    classLines_.clear();
    courseLines_.clear();
    gradeLines_.clear();

    // 创建账号时直接用哈希函数保存密码摘要，不保存明文密码。
    auto addUser = [this](const std::string& id, const std::string& password,
                          const std::string& name, Role role) {
        users_.emplace(id, User(id, hashPassword(id, password), name, role, true));
    };

    addUser("admin", "admin123", "系统管理员", Role::Admin);
    addUser("T001", "teacher123", "李明", Role::Teacher);
    addUser("T002", "teacher123", "王芳", Role::Teacher);
    addUser("S2026001", "student123", "张三", Role::Student);
    addUser("S2026002", "student123", "李四", Role::Student);
    addUser("S2026003", "student123", "王五", Role::Student);
    addUser("S2026004", "student123", "赵六", Role::Student);
    addUser("S2026005", "student123", "孙七", Role::Student);

    // 班级和教师两边都要填对：classes.headTeacherId 与 teachers.managedClassId 必须一致。
    classes_.emplace("C01", SchoolClass{"C01", "计算机2601班", 2026, "T001"});
    classes_.emplace("C02", SchoolClass{"C02", "计算机2602班", 2026, "T002"});

    teachers_.emplace("T001", Teacher("T001", "李明", "男", "C01", "13800000001", "liming@example.com"));
    teachers_.emplace("T002", Teacher("T002", "王芳", "女", "C02", "13800000002", "wangfang@example.com"));

    students_.emplace("S2026001", Student("S2026001", "张三", "男", 2026, "C01",
                                          "13800001001", "zhangsan@example.com"));
    students_.emplace("S2026002", Student("S2026002", "李四", "女", 2026, "C01",
                                          "13800001002", "lisi@example.com"));
    students_.emplace("S2026003", Student("S2026003", "王五", "男", 2026, "C01",
                                          "13800001003", "wangwu@example.com"));
    students_.emplace("S2026004", Student("S2026004", "赵六", "女", 2026, "C01",
                                          "13800001004", "zhaoliu@example.com"));
    students_.emplace("S2026005", Student("S2026005", "孙七", "男", 2026, "C02",
                                          "13800001005", "sunqi@example.com"));

    courses_.emplace("C101", Course{"C101", "程序设计基础", 4.0});
    courses_.emplace("M101", Course{"M101", "高等数学", 4.0});
    courses_.emplace("E101", Course{"E101", "大学英语", 3.0});

    // 15 条成绩覆盖 5 个学生 × 3 门课程，便于测试总分、平均分、排名和统计。
    grades_ = {
        {"S2026001", "C101", 92.0},
        {"S2026001", "M101", 88.0},
        {"S2026001", "E101", 76.0},
        {"S2026002", "C101", 78.0},
        {"S2026002", "M101", 85.0},
        {"S2026002", "E101", 90.0},
        {"S2026003", "C101", 65.0},
        {"S2026003", "M101", 72.0},
        {"S2026003", "E101", 58.0},
        {"S2026004", "C101", 88.0},
        {"S2026004", "M101", 91.0},
        {"S2026004", "E101", 84.0},
        {"S2026005", "C101", 73.0},
        {"S2026005", "M101", 69.0},
        {"S2026005", "E101", 80.0},
    };
}

/*
 * 读取 users.txt。
 * 支持旧 5 列格式（id/passwordHash/name/role/enabled）和当前 7 列格式
 * （增加 failedAttempts、locked）。空行和 # 开头行跳过；任何字段不合法都立即报错并带行号。
 * userLines_ 记录每个账号所在行，供后续跨表校验定位。
 */
bool DataStore::loadUsers(std::string& error) {
    std::ifstream in(dataDir_ / "users.txt");
    if (!in) {
        error = "无法读取 users.txt";
        return false;
    }
    users_.clear();
    userLines_.clear();
    std::string line;
    std::size_t lineNo = 0;
    while (std::getline(in, line)) {
        ++lineNo;
        const std::string cleaned = trim(line);
        if (cleaned.empty() || cleaned[0] == '#') continue;
        const auto fields = split(cleaned, '|');
        // 5 列是旧格式，7 列会多出失败次数和锁定标记。
        if (fields.size() != 5 && fields.size() != 7) {
            error = "users.txt 第 " + std::to_string(lineNo) + " 行字段数量不正确";
            return false;
        }
        if (fields[0].empty() || fields[1].empty() || fields[2].empty()) {
            error = "users.txt 第 " + std::to_string(lineNo) + " 行 id、密码哈希或姓名为空";
            return false;
        }
        if (users_.count(fields[0])) {
            error = "users.txt 第 " + std::to_string(lineNo) + " 行账号 id 重复";
            return false;
        }
        Role role = Role::Student;
        if (!parseRole(fields[3], role)) {
            error = "users.txt 第 " + std::to_string(lineNo) + " 行角色非法";
            return false;
        }
        bool enabled = true;
        if (!parseBool(fields[4], enabled)) {
            error = "users.txt 第 " + std::to_string(lineNo) + " 行 enabled 不是布尔值";
            return false;
        }
        int failedAttempts = 0;
        bool locked = false;
        // 旧格式没有这两个字段，默认按“0 次失败、未锁定”处理。
        if (fields.size() == 7) {
            if (!parseIntStrict(fields[5], failedAttempts) || failedAttempts < 0) {
                error = "users.txt 第 " + std::to_string(lineNo) + " 行失败登录次数非法";
                return false;
            }
            if (!parseBool(fields[6], locked)) {
                error = "users.txt 第 " + std::to_string(lineNo) + " 行 locked 不是布尔值";
                return false;
            }
        }
        users_.emplace(fields[0], User(fields[0], fields[1], fields[2], role, enabled,
                                       failedAttempts, locked));
        userLines_[fields[0]] = lineNo;
    }
    return true;
}

/*
 * 读取 students.txt（7 列：id/name/gender/grade/classId/phone/email）。
 * 这里只检查本表语法；班级是否存在、学生档案是否与账号对应，留给 validate() 统一处理。
 */
bool DataStore::loadStudents(std::string& error) {
    std::ifstream in(dataDir_ / "students.txt");
    if (!in) {
        error = "无法读取 students.txt";
        return false;
    }
    students_.clear();
    studentLines_.clear();
    std::string line;
    std::size_t lineNo = 0;
    while (std::getline(in, line)) {
        ++lineNo;
        const std::string cleaned = trim(line);
        if (cleaned.empty() || cleaned[0] == '#') continue;
        const auto fields = split(cleaned, '|');
        if (fields.size() != 7) {
            error = "students.txt 第 " + std::to_string(lineNo) + " 行字段数量不正确";
            return false;
        }
        if (fields[0].empty() || fields[1].empty() || fields[2].empty() || fields[4].empty()) {
            error = "students.txt 第 " + std::to_string(lineNo) + " 行学号、姓名、性别或班级为空";
            return false;
        }
        if (students_.count(fields[0])) {
            error = "students.txt 第 " + std::to_string(lineNo) + " 行学号重复";
            return false;
        }
        int grade = 0;
        if (!parseIntStrict(fields[3], grade)) {
            error = "students.txt 第 " + std::to_string(lineNo) + " 行年级不是整数";
            return false;
        }
        students_.emplace(fields[0], Student(fields[0], fields[1], fields[2], grade,
                                             fields[4], fields[5], fields[6]));
        studentLines_[fields[0]] = lineNo;
    }
    return true;
}

/*
 * 读取 teachers.txt（6 列：id/name/gender/managedClassId/phone/email）。
 * managedClassId 可以为空（暂未分配班级）；与班级的双向关系在 validate() 中检查。
 */
bool DataStore::loadTeachers(std::string& error) {
    std::ifstream in(dataDir_ / "teachers.txt");
    if (!in) {
        error = "无法读取 teachers.txt";
        return false;
    }
    teachers_.clear();
    teacherLines_.clear();
    std::string line;
    std::size_t lineNo = 0;
    while (std::getline(in, line)) {
        ++lineNo;
        const std::string cleaned = trim(line);
        if (cleaned.empty() || cleaned[0] == '#') continue;
        const auto fields = split(cleaned, '|');
        if (fields.size() != 6) {
            error = "teachers.txt 第 " + std::to_string(lineNo) + " 行字段数量不正确";
            return false;
        }
        if (fields[0].empty() || fields[1].empty() || fields[2].empty()) {
            error = "teachers.txt 第 " + std::to_string(lineNo) + " 行教师 id、姓名或性别为空";
            return false;
        }
        if (teachers_.count(fields[0])) {
            error = "teachers.txt 第 " + std::to_string(lineNo) + " 行教师 id 重复";
            return false;
        }
        teachers_.emplace(fields[0], Teacher(fields[0], fields[1], fields[2],
                                             fields[3], fields[4], fields[5]));
        teacherLines_[fields[0]] = lineNo;
    }
    return true;
}

/*
 * 读取 classes.txt（4 列：id/name/grade/headTeacherId）。
 * headTeacherId 可以为空（暂未指定班主任）；班主任是否存在、是否双向一致在 validate() 中检查。
 */
bool DataStore::loadClasses(std::string& error) {
    std::ifstream in(dataDir_ / "classes.txt");
    if (!in) {
        error = "无法读取 classes.txt";
        return false;
    }
    classes_.clear();
    classLines_.clear();
    std::string line;
    std::size_t lineNo = 0;
    while (std::getline(in, line)) {
        ++lineNo;
        const std::string cleaned = trim(line);
        if (cleaned.empty() || cleaned[0] == '#') continue;
        const auto fields = split(cleaned, '|');
        if (fields.size() != 4) {
            error = "classes.txt 第 " + std::to_string(lineNo) + " 行字段数量不正确";
            return false;
        }
        if (fields[0].empty() || fields[1].empty()) {
            error = "classes.txt 第 " + std::to_string(lineNo) + " 行班级 id 或名称为空";
            return false;
        }
        if (classes_.count(fields[0])) {
            error = "classes.txt 第 " + std::to_string(lineNo) + " 行班级 id 重复";
            return false;
        }
        int grade = 0;
        if (!parseIntStrict(fields[2], grade)) {
            error = "classes.txt 第 " + std::to_string(lineNo) + " 行年级不是整数";
            return false;
        }
        classes_.emplace(fields[0], SchoolClass{fields[0], fields[1], grade, fields[3]});
        classLines_[fields[0]] = lineNo;
    }
    return true;
}

/*
 * 读取 courses.txt（3 列：id/name/credit）。
 * 课程 id 不能重复，学分必须能解析成大于 0 的有限小数。
 */
bool DataStore::loadCourses(std::string& error) {
    std::ifstream in(dataDir_ / "courses.txt");
    if (!in) {
        error = "无法读取 courses.txt";
        return false;
    }
    courses_.clear();
    courseLines_.clear();
    std::string line;
    std::size_t lineNo = 0;
    while (std::getline(in, line)) {
        ++lineNo;
        const std::string cleaned = trim(line);
        if (cleaned.empty() || cleaned[0] == '#') continue;
        const auto fields = split(cleaned, '|');
        if (fields.size() != 3) {
            error = "courses.txt 第 " + std::to_string(lineNo) + " 行字段数量不正确";
            return false;
        }
        if (fields[0].empty() || fields[1].empty()) {
            error = "courses.txt 第 " + std::to_string(lineNo) + " 行课程 id 或名称为空";
            return false;
        }
        if (courses_.count(fields[0])) {
            error = "courses.txt 第 " + std::to_string(lineNo) + " 行课程 id 重复";
            return false;
        }
        double credit = 0.0;
        if (!parseDoubleStrict(fields[2], credit) || !(credit > 0.0)) {
            error = "courses.txt 第 " + std::to_string(lineNo) + " 行学分非法";
            return false;
        }
        courses_.emplace(fields[0], Course{fields[0], fields[1], credit});
        courseLines_[fields[0]] = lineNo;
    }
    return true;
}

/*
 * 读取 grades.txt（3 列：studentId/courseId/score）。
 * 这里检查行格式、成绩 0～100 和同一学生同一课程重复；学生/课程引用在后面的 validate() 中检查
 * （validate 也会再次复核成绩范围和重复关系）。
 * grades_ 是成绩记录数组，gradeLines_ 按下标保存每条成绩在文件中的行号。
 */
bool DataStore::loadGrades(std::string& error) {
    std::ifstream in(dataDir_ / "grades.txt");
    if (!in) {
        error = "无法读取 grades.txt";
        return false;
    }
    grades_.clear();
    gradeLines_.clear();
    std::string line;
    std::size_t lineNo = 0;
    // seen 用于检测同一学生同一课程是否在文件中出现多次，并记住首次出现的行号。
    std::map<std::pair<std::string, std::string>, std::size_t> seen;
    while (std::getline(in, line)) {
        ++lineNo;
        const std::string cleaned = trim(line);
        if (cleaned.empty() || cleaned[0] == '#') continue;
        const auto fields = split(cleaned, '|');
        if (fields.size() != 3) {
            error = "grades.txt 第 " + std::to_string(lineNo) + " 行字段数量不正确";
            return false;
        }
        if (fields[0].empty() || fields[1].empty()) {
            error = "grades.txt 第 " + std::to_string(lineNo) + " 行学号或课程 id 为空";
            return false;
        }
        double score = 0.0;
        if (!parseDoubleStrict(fields[2], score) || score < 0.0 || score > 100.0) {
            error = "grades.txt 第 " + std::to_string(lineNo) + " 行成绩非法（应为 0～100）";
            return false;
        }
        const auto key = std::make_pair(fields[0], fields[1]);
        const auto previous = seen.find(key);
        if (previous != seen.end()) {
            error = "grades.txt 第 " + std::to_string(lineNo) + " 行学生 " + fields[0]
                    + " 的课程 " + fields[1] + " 重复（首次出现在第 "
                    + std::to_string(previous->second) + " 行）";
            return false;
        }
        seen.emplace(key, lineNo);
        // grades_ 与 gradeLines_ 同步 push，后面两个容器的下标一一对应。
        grades_.push_back(GradeRecord{fields[0], fields[1], score});
        gradeLines_.push_back(lineNo);
    }
    return true;
}

// 以下 findXxx() 是对外提供的按 id 查找接口；找不到时返回空指针。
// 非 const 版本允许调用方修改对象，const 版本用于只读查询。
User* DataStore::findUser(const std::string& id) {
    const auto it = users_.find(id);
    return it == users_.end() ? nullptr : &it->second;
}

const User* DataStore::findUser(const std::string& id) const {
    const auto it = users_.find(id);
    return it == users_.end() ? nullptr : &it->second;
}

Student* DataStore::findStudent(const std::string& id) {
    const auto it = students_.find(id);
    return it == students_.end() ? nullptr : &it->second;
}

const Student* DataStore::findStudent(const std::string& id) const {
    const auto it = students_.find(id);
    return it == students_.end() ? nullptr : &it->second;
}

Teacher* DataStore::findTeacher(const std::string& id) {
    const auto it = teachers_.find(id);
    return it == teachers_.end() ? nullptr : &it->second;
}

const Teacher* DataStore::findTeacher(const std::string& id) const {
    const auto it = teachers_.find(id);
    return it == teachers_.end() ? nullptr : &it->second;
}

SchoolClass* DataStore::findClass(const std::string& id) {
    const auto it = classes_.find(id);
    return it == classes_.end() ? nullptr : &it->second;
}

const SchoolClass* DataStore::findClass(const std::string& id) const {
    const auto it = classes_.find(id);
    return it == classes_.end() ? nullptr : &it->second;
}

Course* DataStore::findCourse(const std::string& id) {
    const auto it = courses_.find(id);
    return it == courses_.end() ? nullptr : &it->second;
}

const Course* DataStore::findCourse(const std::string& id) const {
    const auto it = courses_.find(id);
    return it == courses_.end() ? nullptr : &it->second;
}

// 成绩保存在 vector 中，所以成绩查找按 (studentId, courseId) 线性扫描；
// 在课程项目的数据规模下，这样实现简单且足够。
GradeRecord* DataStore::findGrade(const std::string& studentId, const std::string& courseId) {
    for (auto& grade : grades_) {
        if (grade.studentId == studentId && grade.courseId == courseId) return &grade;
    }
    return nullptr;
}

const GradeRecord* DataStore::findGrade(const std::string& studentId, const std::string& courseId) const {
    for (const auto& grade : grades_) {
        if (grade.studentId == studentId && grade.courseId == courseId) return &grade;
    }
    return nullptr;
}

} // namespace sms
