#include "sms/ui/ConsoleApp.hpp"

#include <cctype>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <utility>
#include <vector>

namespace sms {
namespace {

const char* roleDisplayName(Role role) {
    switch (role) {
    case Role::Student: return "学生";
    case Role::Teacher: return "教师";
    case Role::Admin: return "超级管理员";
    }
    return "未知";
}

} // namespace

ConsoleApp::ConsoleApp(std::filesystem::path dataDir)
    : dataDir_(std::move(dataDir)),
      store_(dataDir_),
      log_(dataDir_ / "logs.txt"),
      auth_(store_, log_),
      studentService_(store_, auth_),
      teacherService_(store_, log_),
      adminService_(store_, log_),
      reportService_(store_, log_, dataDir_) {}

int ConsoleApp::run() {
    std::string error;
    if (!store_.loadOrCreate(error)) {
        std::cerr << "初始化失败：" << error << '\n';
        return 1;
    }

    std::cout << "===== 学生成绩管理系统（控制台脚手架）=====\n";
    while (true) {
        std::string userId;
        if (!readLine("\n账号（输入 q 退出）：", userId)) break;
        if (userId == "q" || userId == "quit") break;

        std::string password;
        if (!readLine("密码：", password)) break;

        std::string loginError;
        const auto user = auth_.login(userId, password, loginError);
        if (!user) {
            std::cout << "登录失败：" << loginError << '\n';
            continue;
        }

        std::cout << "登录成功，欢迎 " << user->name() << "（" << roleDisplayName(user->role()) << "）\n";
        switch (user->role()) {
        case Role::Student: runStudentMenu(*user); break;
        case Role::Teacher: runTeacherMenu(*user); break;
        case Role::Admin: runAdminMenu(*user); break;
        }
        auth_.logout(*user);
    }
    return 0;
}

void ConsoleApp::runStudentMenu(const User& user) {
    while (true) {
        std::cout << "\n--- 学生菜单 ---\n"
                  << "1. 查看个人信息\n"
                  << "2. 查看成绩、总分、平均分与绩点\n"
                  << "3. 查看班级与单科排名 [待实现]\n"
                  << "4. 查看登录记录\n"
                  << "5. 导出个人成绩报表 [待实现]\n"
                  << "6. 修改登录密码\n"
                  << "0. 退出登录\n";
        const int choice = readChoice();
        if (choice == -1) return;
        if (choice == -2) {
            std::cout << "请输入数字选项。\n";
            continue;
        }

        switch (choice) {
        case 1: {
            const Student* student = studentService_.profile(user.id());
            if (!student) {
                std::cout << "未找到学生档案。\n";
                break;
            }
            const SchoolClass* schoolClass = store_.findClass(student->classId());
            std::cout << "学号：" << student->id() << '\n'
                      << "姓名：" << student->name() << '\n'
                      << "性别：" << student->gender() << '\n'
                      << "年级：" << student->grade() << '\n'
                      << "班级：" << student->classId();
            if (schoolClass) std::cout << "（" << schoolClass->name << "）";
            std::cout << '\n'
                      << "手机：" << student->phone() << '\n'
                      << "邮箱：" << student->email() << '\n';
            break;
        }
        case 2: {
            const GradeSummary summary = studentService_.grades(user.id());
            if (summary.lines.empty()) {
                std::cout << "暂无成绩记录。\n";
                break;
            }
            std::cout << "课程编号 | 课程名称 | 学分 | 成绩\n";
            for (const auto& line : summary.lines) {
                std::cout << line.courseId << " | " << line.courseName << " | "
                          << std::fixed << std::setprecision(1) << line.credit << " | "
                          << line.score << '\n';
            }
            std::cout << "总分：" << summary.total << "，平均分：" << summary.average
                      << "，绩点：" << summary.gpa << '\n';
            break;
        }
        case 3:
            std::cout << "TODO：班级总分/平均分排名和单科排名将在后续迭代实现。\n";
            break;
        case 4:
            printLoginHistory(user.id());
            break;
        case 5:
            std::cout << "TODO：个人成绩报表导出将在后续迭代实现。\n";
            break;
        case 6:
            changePassword(user);
            break;
        case 0:
            return;
        default:
            std::cout << "无效选项。\n";
            break;
        }
    }
}

void ConsoleApp::runTeacherMenu(const User& user) {
    while (true) {
        std::cout << "\n--- 教师菜单 ---\n"
                  << "1. 查看本班学生\n"
                  << "2. 按学号或姓名检索本班学生\n"
                  << "3. 查看本班成绩\n"
                  << "4. 录入或修改成绩\n"
                  << "5. 编辑本班学生信息 [待实现]\n"
                  << "6. 班级统计、排名与图表 [待实现]\n"
                  << "7. 导出班级数据 [待实现]\n"
                  << "8. 修改登录密码\n"
                  << "0. 退出登录\n";
        const int choice = readChoice();
        if (choice == -1) return;
        if (choice == -2) {
            std::cout << "请输入数字选项。\n";
            continue;
        }

        auto printStudents = [](const std::vector<Student>& students) {
            if (students.empty()) {
                std::cout << "本班暂无学生。\n";
                return;
            }
            std::cout << "学号 | 姓名 | 性别 | 年级 | 班级 | 手机 | 邮箱\n";
            for (const auto& student : students) {
                std::cout << student.id() << " | " << student.name() << " | " << student.gender()
                          << " | " << student.grade() << " | " << student.classId() << " | "
                          << student.phone() << " | " << student.email() << '\n';
            }
        };

        switch (choice) {
        case 1:
            printStudents(teacherService_.classStudents(user.id()));
            break;
        case 2: {
            std::string keyword;
            if (!readLine("请输入学号或姓名关键字：", keyword)) return;
            printStudents(teacherService_.searchClassStudents(user.id(), keyword));
            break;
        }
        case 3: {
            const auto grades = teacherService_.classGrades(user.id());
            if (grades.empty()) {
                std::cout << "本班暂无成绩记录。\n";
                break;
            }
            std::cout << "学号 | 姓名 | 课程 | 成绩\n";
            for (const auto& grade : grades) {
                const Student* student = store_.findStudent(grade.studentId);
                std::cout << grade.studentId << " | " << (student ? student->name() : "未知")
                          << " | " << grade.courseId << " | " << std::fixed << std::setprecision(1)
                          << grade.score << '\n';
            }
            break;
        }
        case 4: {
            std::string studentId;
            std::string courseId;
            std::string scoreText;
            if (!readLine("学生学号：", studentId)) return;
            if (!readLine("课程编号：", courseId)) return;
            if (!readLine("成绩（0-100）：", scoreText)) return;
            double score = 0.0;
            if (!parseDoubleValue(scoreText, score)) {
                std::cout << "成绩格式不正确。\n";
                break;
            }
            std::string error;
            if (teacherService_.setGrade(user.id(), studentId, courseId, score, error)) {
                std::cout << "成绩已保存。\n";
            } else {
                std::cout << "保存失败：" << error << '\n';
            }
            break;
        }
        case 5:
            std::cout << "TODO：编辑本班学生信息将在后续迭代实现。\n";
            break;
        case 6:
            std::cout << "TODO：班级统计、排名与图表将在后续迭代实现。\n";
            break;
        case 7:
            std::cout << "TODO：班级数据导出将在后续迭代实现。\n";
            break;
        case 8:
            changePassword(user);
            break;
        case 0:
            return;
        default:
            std::cout << "无效选项。\n";
            break;
        }
    }
}

void ConsoleApp::runAdminMenu(const User& user) {
    while (true) {
        std::cout << "\n--- 超级管理员菜单 ---\n"
                  << "1. 查看全部账号\n"
                  << "2. 新增/删除/禁用账号、重置密码 [待实现]\n"
                  << "3. 数据概览\n"
                  << "4. 查看最近操作日志\n"
                  << "5. 清空操作日志\n"
                  << "6. 备份数据\n"
                  << "7. 批量导入/导出 [待实现]\n"
                  << "8. 数据可视化统计 [待实现]\n"
                  << "9. 修改登录密码\n"
                  << "0. 退出登录\n";
        const int choice = readChoice();
        if (choice == -1) return;
        if (choice == -2) {
            std::cout << "请输入数字选项。\n";
            continue;
        }

        switch (choice) {
        case 1: {
            const auto users = adminService_.listUsers();
            std::cout << "账号 | 姓名 | 角色 | 状态\n";
            for (const auto& item : users) {
                std::cout << item.id() << " | " << item.name() << " | "
                          << roleDisplayName(item.role()) << " | "
                          << (item.enabled() ? "启用" : "禁用") << '\n';
            }
            break;
        }
        case 2:
            std::cout << "TODO：批量账号管理、禁用/启用和密码重置将在后续迭代实现。\n";
            break;
        case 3:
            std::cout << "账号：" << store_.users().size()
                      << "，学生：" << store_.students().size()
                      << "，教师：" << store_.teachers().size()
                      << "，班级：" << store_.classes().size()
                      << "，课程：" << store_.courses().size()
                      << "，成绩记录：" << store_.grades().size() << '\n';
            break;
        case 4: {
            const auto logs = adminService_.recentLogs(50);
            if (logs.empty()) {
                std::cout << "暂无操作日志。\n";
                break;
            }
            std::cout << "时间 | 账号 | 身份 | 操作 | 详情\n";
            for (const auto& entry : logs) {
                std::cout << entry.time << " | " << entry.userId << " | " << entry.role
                          << " | " << entry.action << " | " << entry.detail << '\n';
            }
            break;
        }
        case 5: {
            std::string answer;
            if (!readLine("确认清空操作日志？(y/N)：", answer)) return;
            if (answer != "y" && answer != "Y") {
                std::cout << "已取消。\n";
                break;
            }
            std::string error;
            if (adminService_.clearLogs(user.id(), error)) {
                std::cout << "操作日志已清空。\n";
            } else {
                std::cout << "清空失败：" << error << '\n';
            }
            break;
        }
        case 6: {
            std::string targetText;
            if (!readLine("备份目录（默认 backup）：", targetText)) return;
            if (targetText.empty()) targetText = "backup";
            std::string error;
            if (reportService_.backupData(user.id(), std::filesystem::path(targetText), error)) {
                std::cout << "备份完成：" << targetText << '\n';
            } else {
                std::cout << "备份失败：" << error << '\n';
            }
            break;
        }
        case 7:
            std::cout << "TODO：批量 TXT 导入导出将在后续迭代实现。\n";
            break;
        case 8:
            std::cout << "TODO：成绩分布图、分数段统计将在后续迭代实现。\n";
            break;
        case 9:
            changePassword(user);
            break;
        case 0:
            return;
        default:
            std::cout << "无效选项。\n";
            break;
        }
    }
}

bool ConsoleApp::changePassword(const User& user) {
    std::string oldPassword;
    std::string newPassword;
    std::string confirmPassword;
    if (!readLine("原密码：", oldPassword)) return false;
    if (!readLine("新密码：", newPassword)) return false;
    if (!readLine("确认新密码：", confirmPassword)) return false;
    if (newPassword != confirmPassword) {
        std::cout << "两次输入的新密码不一致。\n";
        return false;
    }
    std::string error;
    if (!auth_.changePassword(user.id(), oldPassword, newPassword, error)) {
        std::cout << "修改失败：" << error << '\n';
        return false;
    }
    std::cout << "密码修改成功。\n";
    return true;
}

void ConsoleApp::printLoginHistory(const std::string& userId) const {
    const auto entries = studentService_.loginHistory(userId, 20);
    if (entries.empty()) {
        std::cout << "暂无登录记录。\n";
        return;
    }
    std::cout << "时间 | 操作 | 结果\n";
    for (const auto& entry : entries) {
        std::cout << entry.time << " | " << entry.action << " | " << entry.detail << '\n';
    }
}

bool ConsoleApp::readLine(const std::string& prompt, std::string& value) {
    std::cout << prompt;
    if (!std::getline(std::cin, value)) return false;
    value = trim(value);
    return true;
}

std::string ConsoleApp::trim(const std::string& text) {
    std::size_t begin = 0;
    while (begin < text.size() && std::isspace(static_cast<unsigned char>(text[begin]))) ++begin;
    std::size_t end = text.size();
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1]))) --end;
    return text.substr(begin, end - begin);
}

int ConsoleApp::readChoice() {
    std::string line;
    if (!readLine("请选择：", line)) return -1;
    if (line.empty()) return -2;
    try {
        std::size_t consumed = 0;
        const int value = std::stoi(line, &consumed);
        return consumed == line.size() ? value : -2;
    } catch (const std::exception&) {
        return -2;
    }
}

bool ConsoleApp::parseDoubleValue(const std::string& text, double& value) {
    try {
        std::size_t consumed = 0;
        value = std::stod(text, &consumed);
        return consumed == text.size();
    } catch (const std::exception&) {
        return false;
    }
}

} // namespace sms
