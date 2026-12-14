#include "sms/storage/DataStore.hpp"

#include "sms/PasswordHasher.hpp"

#include <cctype>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace sms {
namespace {

std::string trim(const std::string& text) {
    std::size_t begin = 0;
    while (begin < text.size() && std::isspace(static_cast<unsigned char>(text[begin]))) ++begin;
    std::size_t end = text.size();
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1]))) --end;
    return text.substr(begin, end - begin);
}

std::vector<std::string> split(const std::string& line, char delimiter) {
    std::vector<std::string> fields;
    std::size_t start = 0;
    while (true) {
        const std::size_t pos = line.find(delimiter, start);
        if (pos == std::string::npos) {
            fields.push_back(line.substr(start));
            break;
        }
        fields.push_back(line.substr(start, pos - start));
        start = pos + 1;
    }
    return fields;
}

bool parseDouble(const std::string& text, double& value) {
    try {
        value = std::stod(text);
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

} // namespace

DataStore::DataStore(std::filesystem::path dataDir) : dataDir_(std::move(dataDir)) {}

bool DataStore::loadOrCreate(std::string& error) {
    std::error_code ec;
    std::filesystem::create_directories(dataDir_, ec);
    if (ec) {
        error = "无法创建数据目录 " + dataDir_.string() + "：" + ec.message();
        return false;
    }

    if (!std::filesystem::exists(dataDir_ / "users.txt", ec)) {
        seedDemoData();
        if (!save(error)) return false;
    }

    return loadUsers(error) && loadStudents(error) && loadTeachers(error)
           && loadClasses(error) && loadCourses(error) && loadGrades(error);
}

bool DataStore::save(std::string& error) const {
    std::error_code ec;
    std::filesystem::create_directories(dataDir_, ec);
    if (ec) {
        error = "无法创建数据目录 " + dataDir_.string() + "：" + ec.message();
        return false;
    }

    {
        std::ofstream out(dataDir_ / "users.txt", std::ios::binary | std::ios::trunc);
        if (!out) {
            error = "无法写入 users.txt";
            return false;
        }
        out << "# id|passwordHash|name|role|enabled\n";
        for (const auto& [id, user] : users_) {
            out << user.id() << '|' << user.passwordHash() << '|' << user.name() << '|'
                << roleToString(user.role()) << '|' << (user.enabled() ? 1 : 0) << '\n';
        }
        if (!out) {
            error = "写入 users.txt 失败";
            return false;
        }
    }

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

void DataStore::seedDemoData() {
    users_.clear();
    students_.clear();
    teachers_.clear();
    classes_.clear();
    courses_.clear();
    grades_.clear();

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

bool DataStore::loadUsers(std::string& error) {
    std::ifstream in(dataDir_ / "users.txt");
    if (!in) {
        error = "无法读取 users.txt";
        return false;
    }
    users_.clear();
    std::string line;
    std::size_t lineNo = 0;
    while (std::getline(in, line)) {
        ++lineNo;
        const std::string cleaned = trim(line);
        if (cleaned.empty() || cleaned[0] == '#') continue;
        const auto fields = split(cleaned, '|');
        if (fields.size() < 5) {
            error = "users.txt 第 " + std::to_string(lineNo) + " 行字段不足";
            return false;
        }
        if (fields[0].empty() || users_.count(fields[0])) {
            error = "users.txt 第 " + std::to_string(lineNo) + " 行 id 为空或重复";
            return false;
        }
        const bool enabled = fields[4] == "1" || fields[4] == "true";
        users_.emplace(fields[0], User(fields[0], fields[1], fields[2],
                                       roleFromString(fields[3]), enabled));
    }
    return true;
}

bool DataStore::loadStudents(std::string& error) {
    std::ifstream in(dataDir_ / "students.txt");
    if (!in) {
        error = "无法读取 students.txt";
        return false;
    }
    students_.clear();
    std::string line;
    std::size_t lineNo = 0;
    while (std::getline(in, line)) {
        ++lineNo;
        const std::string cleaned = trim(line);
        if (cleaned.empty() || cleaned[0] == '#') continue;
        const auto fields = split(cleaned, '|');
        if (fields.size() < 7) {
            error = "students.txt 第 " + std::to_string(lineNo) + " 行字段不足";
            return false;
        }
        int grade = 0;
        try {
            grade = std::stoi(fields[3]);
        } catch (const std::exception&) {
            error = "students.txt 第 " + std::to_string(lineNo) + " 行年级不是整数";
            return false;
        }
        if (fields[0].empty() || students_.count(fields[0])) {
            error = "students.txt 第 " + std::to_string(lineNo) + " 行 id 为空或重复";
            return false;
        }
        students_.emplace(fields[0], Student(fields[0], fields[1], fields[2], grade,
                                             fields[4], fields[5], fields[6]));
    }
    return true;
}

bool DataStore::loadTeachers(std::string& error) {
    std::ifstream in(dataDir_ / "teachers.txt");
    if (!in) {
        error = "无法读取 teachers.txt";
        return false;
    }
    teachers_.clear();
    std::string line;
    std::size_t lineNo = 0;
    while (std::getline(in, line)) {
        ++lineNo;
        const std::string cleaned = trim(line);
        if (cleaned.empty() || cleaned[0] == '#') continue;
        const auto fields = split(cleaned, '|');
        if (fields.size() < 6) {
            error = "teachers.txt 第 " + std::to_string(lineNo) + " 行字段不足";
            return false;
        }
        if (fields[0].empty() || teachers_.count(fields[0])) {
            error = "teachers.txt 第 " + std::to_string(lineNo) + " 行 id 为空或重复";
            return false;
        }
        teachers_.emplace(fields[0], Teacher(fields[0], fields[1], fields[2],
                                             fields[3], fields[4], fields[5]));
    }
    return true;
}

bool DataStore::loadClasses(std::string& error) {
    std::ifstream in(dataDir_ / "classes.txt");
    if (!in) {
        error = "无法读取 classes.txt";
        return false;
    }
    classes_.clear();
    std::string line;
    std::size_t lineNo = 0;
    while (std::getline(in, line)) {
        ++lineNo;
        const std::string cleaned = trim(line);
        if (cleaned.empty() || cleaned[0] == '#') continue;
        const auto fields = split(cleaned, '|');
        if (fields.size() < 4) {
            error = "classes.txt 第 " + std::to_string(lineNo) + " 行字段不足";
            return false;
        }
        int grade = 0;
        try {
            grade = std::stoi(fields[2]);
        } catch (const std::exception&) {
            error = "classes.txt 第 " + std::to_string(lineNo) + " 行年级不是整数";
            return false;
        }
        if (fields[0].empty() || classes_.count(fields[0])) {
            error = "classes.txt 第 " + std::to_string(lineNo) + " 行 id 为空或重复";
            return false;
        }
        classes_.emplace(fields[0], SchoolClass{fields[0], fields[1], grade, fields[3]});
    }
    return true;
}

bool DataStore::loadCourses(std::string& error) {
    std::ifstream in(dataDir_ / "courses.txt");
    if (!in) {
        error = "无法读取 courses.txt";
        return false;
    }
    courses_.clear();
    std::string line;
    std::size_t lineNo = 0;
    while (std::getline(in, line)) {
        ++lineNo;
        const std::string cleaned = trim(line);
        if (cleaned.empty() || cleaned[0] == '#') continue;
        const auto fields = split(cleaned, '|');
        if (fields.size() < 3) {
            error = "courses.txt 第 " + std::to_string(lineNo) + " 行字段不足";
            return false;
        }
        double credit = 0.0;
        if (!parseDouble(fields[2], credit)) {
            error = "courses.txt 第 " + std::to_string(lineNo) + " 行学分不是数字";
            return false;
        }
        if (fields[0].empty() || courses_.count(fields[0])) {
            error = "courses.txt 第 " + std::to_string(lineNo) + " 行 id 为空或重复";
            return false;
        }
        courses_.emplace(fields[0], Course{fields[0], fields[1], credit});
    }
    return true;
}

bool DataStore::loadGrades(std::string& error) {
    std::ifstream in(dataDir_ / "grades.txt");
    if (!in) {
        error = "无法读取 grades.txt";
        return false;
    }
    grades_.clear();
    std::string line;
    std::size_t lineNo = 0;
    while (std::getline(in, line)) {
        ++lineNo;
        const std::string cleaned = trim(line);
        if (cleaned.empty() || cleaned[0] == '#') continue;
        const auto fields = split(cleaned, '|');
        if (fields.size() < 3) {
            error = "grades.txt 第 " + std::to_string(lineNo) + " 行字段不足";
            return false;
        }
        double score = 0.0;
        if (!parseDouble(fields[2], score) || score < 0.0 || score > 100.0) {
            error = "grades.txt 第 " + std::to_string(lineNo) + " 行成绩非法";
            return false;
        }
        grades_.push_back(GradeRecord{fields[0], fields[1], score});
    }
    return true;
}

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
