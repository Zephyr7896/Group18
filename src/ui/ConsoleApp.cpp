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
      reportService_(store_, log_, dataDir_),
      gradeStats_(dataDir_.string()) {}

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
                  << "3. 查看学业统计与班级排名\n"
                  << "4. 查看登录记录\n"
                  << "5. 导出个人成绩报表\n"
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
        case 3: {
            configureGradeStats(user);
            group18::GradeStatsConsole statsUi(gradeStats_);
            log_.log(user.id(), roleToString(user.role()), "查看学业统计", user.id());
            statsUi.studentReportPrompt(user.id());
            break;
        }
        case 4:
            printLoginHistory(user.id());
            break;
        case 5:
            handleStudentExport(user);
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
                  << "6. 班级统计、排名与图表\n"
                  << "7. 导出班级数据\n"
                  << "8. 批量导入本班成绩\n"
                  << "9. 修改登录密码\n"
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
        case 6: {
            const Teacher* teacher = store_.findTeacher(user.id());
            if (!teacher) {
                std::cout << "未找到教师档案。\n";
                break;
            }
            runClassStatsMenu(user, teacher->managedClassId());
            break;
        }
        case 7:
            handleTeacherExport(user);
            break;
        case 8:
            handleTeacherImport(user);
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

void ConsoleApp::runAdminMenu(const User& user) {
    while (true) {
        std::cout << "\n--- 超级管理员菜单 ---\n"
                  << "1. 查看全部账号\n"
                  << "2. 账号管理（新增/删除/启用禁用/重置密码/解锁）\n"
                  << "3. 数据概览\n"
                  << "4. 查看/检索/导出操作日志\n"
                  << "5. 清空操作日志\n"
                  << "6. 备份/恢复数据\n"
                  << "7. 批量导入/导出\n"
                  << "8. 排名、统计与可视化\n"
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
            runAccountManagementMenu(user);
            break;
        case 3:
            std::cout << "账号：" << store_.users().size()
                      << "，学生：" << store_.students().size()
                      << "，教师：" << store_.teachers().size()
                      << "，班级：" << store_.classes().size()
                      << "，课程：" << store_.courses().size()
                      << "，成绩记录：" << store_.grades().size() << '\n';
            break;
        case 4:
            runLogMenu(user);
            break;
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
        case 6:
            runBackupMenu(user);
            break;
        case 7:
            runBatchImportExportMenu(user);
            break;
        case 8: {
            std::string classId;
            if (!chooseClassForStats(classId)) break;
            runClassStatsMenu(user, classId);
            break;
        }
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

void ConsoleApp::runAccountManagementMenu(const User& user) {
    while (true) {
        std::cout << "\n--- 账号管理 ---\n"
                  << "1. 查看全部账号\n"
                  << "2. 新增账号\n"
                  << "3. 删除账号\n"
                  << "4. 启用/禁用账号\n"
                  << "5. 重置密码\n"
                  << "6. 解锁账号\n"
                  << "0. 返回\n";
        const int choice = readChoice();
        if (choice == -1) return;
        if (choice == -2) {
            std::cout << "请输入数字选项。\n";
            continue;
        }
        std::string error;
        if (choice == 0) return;
        if (choice == 1) {
            const auto users = adminService_.listUsers();
            std::cout << "账号 | 姓名 | 角色 | 状态 | 锁定\n";
            for (const auto& item : users) {
                std::cout << item.id() << " | " << item.name() << " | "
                          << roleDisplayName(item.role()) << " | "
                          << (item.enabled() ? "启用" : "禁用") << " | "
                          << (item.locked() ? "已锁定" : "正常") << '\n';
            }
        } else if (choice == 2) {
            std::string username;
            std::string password;
            if (!readLine("新账号：", username)) return;
            std::cout << "1. 学生  2. 教师  3. 超级管理员\n";
            const int roleChoice = readChoice();
            if (roleChoice < 1 || roleChoice > 3) {
                std::cout << "角色无效。\n";
                continue;
            }
            if (!readLine("初始密码（至少 6 位）：", password)) return;
            const Role role = roleChoice == 1 ? Role::Student
                              : (roleChoice == 2 ? Role::Teacher : Role::Admin);
            if (adminService_.addAccount(user.id(), username, role, password, error)) {
                std::cout << "账号已创建。\n";
            } else {
                std::cout << "创建失败：" << error << '\n';
            }
        } else if (choice == 3) {
            std::string username;
            std::string answer;
            if (!readLine("要删除的账号：", username)) return;
            if (!readLine("确认删除该账号？(y/N)：", answer)) return;
            if (answer != "y" && answer != "Y") {
                std::cout << "已取消。\n";
                continue;
            }
            if (adminService_.removeAccount(user.id(), username, error)) {
                std::cout << "账号已删除。\n";
            } else {
                std::cout << "删除失败：" << error << '\n';
            }
        } else if (choice == 4) {
            std::string username;
            std::string answer;
            if (!readLine("账号：", username)) return;
            if (!readLine("启用还是禁用？(y=启用, n=禁用)：", answer)) return;
            if (answer != "y" && answer != "Y" && answer != "n" && answer != "N") {
                std::cout << "请输入 y 或 n。\n";
                continue;
            }
            const bool enabled = answer == "y" || answer == "Y";
            if (adminService_.setAccountEnabled(user.id(), username, enabled, error)) {
                std::cout << (enabled ? "账号已启用。\n" : "账号已禁用。\n");
            } else {
                std::cout << "操作失败：" << error << '\n';
            }
        } else if (choice == 5) {
            std::string username;
            std::string password;
            if (!readLine("账号：", username)) return;
            if (!readLine("新密码（至少 6 位）：", password)) return;
            if (adminService_.resetPassword(user.id(), username, password, error)) {
                std::cout << "密码已重置，账号已解锁。\n";
            } else {
                std::cout << "重置失败：" << error << '\n';
            }
        } else if (choice == 6) {
            std::string username;
            if (!readLine("账号：", username)) return;
            if (adminService_.unlockAccount(user.id(), username, error)) {
                std::cout << "账号已解锁。\n";
            } else {
                std::cout << "解锁失败：" << error << '\n';
            }
        } else {
            std::cout << "无效选项。\n";
        }
    }
}

void ConsoleApp::printLogEntries(const std::vector<LogEntry>& entries) const {
    if (entries.empty()) {
        std::cout << "暂无操作日志。\n";
        return;
    }
    std::cout << "时间 | 账号 | 身份 | 操作 | 详情\n";
    for (const auto& entry : entries) {
        std::cout << entry.time << " | " << entry.userId << " | " << entry.role << " | "
                  << entry.action << " | " << entry.detail << '\n';
    }
}

void ConsoleApp::handleStudentExport(const User& user) {
    std::string courseId;
    if (!readLine("课程编号（留空导出全部成绩）：", courseId)) return;
    std::string outputText;
    if (!readLine("导出目录（默认 exports）：", outputText)) return;
    if (outputText.empty()) outputText = "exports";

    std::filesystem::path written;
    std::string error;
    if (reportService_.exportStudentReport(user.id(), courseId, std::filesystem::u8path(outputText),
                                           user.id(), written, error)) {
        std::cout << "导出成功：" << written.u8string() << '\n';
    } else {
        std::cout << "导出失败：" << error << '\n';
    }
}

void ConsoleApp::handleTeacherExport(const User& user) {
    const Teacher* teacher = store_.findTeacher(user.id());
    if (!teacher) {
        std::cout << "未找到教师档案。\n";
        return;
    }
    std::string outputText;
    if (!readLine("导出目录（默认 exports）：", outputText)) return;
    if (outputText.empty()) outputText = "exports";

    std::vector<std::filesystem::path> files;
    std::string error;
    if (reportService_.exportClassReports(teacher->managedClassId(),
                                          std::filesystem::u8path(outputText), user.id(), files, error)) {
        std::cout << "导出成功：\n";
        for (const auto& file : files) std::cout << "  " << file.u8string() << '\n';
    } else {
        std::cout << "导出失败：" << error << '\n';
    }
}

void ConsoleApp::handleTeacherImport(const User& user) {
    const Teacher* teacher = store_.findTeacher(user.id());
    if (!teacher) {
        std::cout << "未找到教师档案。\n";
        return;
    }
    std::string inputText;
    if (!readLine("成绩导入文件路径：", inputText)) return;

    std::size_t count = 0;
    std::string error;
    if (reportService_.importGrades(std::filesystem::u8path(inputText), teacher->managedClassId(),
                                    user.id(), count, error)) {
        std::cout << "批量导入成功，共导入 " << count << " 条成绩。\n";
    } else {
        std::cout << "批量导入失败：" << error << '\n';
    }
}

void ConsoleApp::runLogMenu(const User& user) {
    while (true) {
        std::cout << "\n--- 操作日志 ---\n"
                  << "1. 查看最近 50 条\n"
                  << "2. 按条件检索\n"
                  << "3. 导出全部日志\n"
                  << "0. 返回\n";
        const int choice = readChoice();
        if (choice == -1) return;
        if (choice == -2) {
            std::cout << "请输入数字选项。\n";
            continue;
        }

        switch (choice) {
        case 1:
            printLogEntries(adminService_.recentLogs(50));
            break;
        case 2: {
            std::string userId;
            std::string role;
            std::string action;
            std::string start;
            std::string end;
            if (!readLine("账号（留空不限）：", userId)) return;
            if (!readLine("身份（学生/教师/管理员，留空不限）：", role)) return;
            if (role == "学生") role = "student";
            else if (role == "教师") role = "teacher";
            else if (role == "管理员" || role == "超级管理员") role = "admin";
            if (!readLine("操作（留空不限）：", action)) return;
            if (!readLine("开始时间（YYYY-MM-DD 或 YYYY-MM-DD HH:MM:SS，留空不限）：", start)) return;
            if (!readLine("结束时间（同上，留空不限）：", end)) return;

            LogFilter filter;
            filter.userId = userId;
            filter.role = role;
            filter.action = action;
            filter.startTime = start;
            filter.endTime = end;
            filter.limit = 200;
            printLogEntries(adminService_.searchLogs(filter));
            break;
        }
        case 3: {
            std::string outputText;
            if (!readLine("导出目录（默认 exports）：", outputText)) return;
            if (outputText.empty()) outputText = "exports";
            std::filesystem::path written;
            std::string error;
            if (reportService_.exportLogs(std::filesystem::u8path(outputText), LogFilter{},
                                          user.id(), written, error)) {
                std::cout << "导出成功：" << written.u8string() << '\n';
            } else {
                std::cout << "导出失败：" << error << '\n';
            }
            break;
        }
        case 0:
            return;
        default:
            std::cout << "无效选项。\n";
            break;
        }
    }
}

void ConsoleApp::runBackupMenu(const User& user) {
    while (true) {
        std::cout << "\n--- 备份/恢复 ---\n"
                  << "1. 备份数据\n"
                  << "2. 恢复数据\n"
                  << "0. 返回\n";
        const int choice = readChoice();
        if (choice == -1) return;
        if (choice == -2) {
            std::cout << "请输入数字选项。\n";
            continue;
        }

        switch (choice) {
        case 1: {
            std::string targetText;
            if (!readLine("备份目录（默认 backup）：", targetText)) return;
            if (targetText.empty()) targetText = "backup";
            std::string error;
            if (reportService_.backupData(user.id(), std::filesystem::u8path(targetText), error)) {
                std::cout << "备份完成：" << std::filesystem::u8path(targetText).u8string() << '\n';
            } else {
                std::cout << "备份失败：" << error << '\n';
            }
            break;
        }
        case 2: {
            std::string sourceText;
            if (!readLine("备份目录：", sourceText)) return;
            if (sourceText.empty()) {
                std::cout << "备份目录不能为空。\n";
                break;
            }
            std::string answer;
            if (!readLine("确认从该目录恢复？当前数据会被覆盖 (y/N)：", answer)) return;
            if (answer != "y" && answer != "Y") {
                std::cout << "已取消。\n";
                break;
            }
            std::string error;
            if (reportService_.restoreData(user.id(), std::filesystem::u8path(sourceText), error)) {
                std::cout << "恢复完成。\n";
            } else {
                std::cout << "恢复失败：" << error << '\n';
            }
            break;
        }
        case 0:
            return;
        default:
            std::cout << "无效选项。\n";
            break;
        }
    }
}

void ConsoleApp::runBatchImportExportMenu(const User& user) {
    while (true) {
        std::cout << "\n--- 批量导入/导出 ---\n"
                  << "1. 批量导入成绩（TXT）\n"
                  << "2. 导出班级四类报表\n"
                  << "3. 导出操作日志（TXT）\n"
                  << "0. 返回\n";
        const int choice = readChoice();
        if (choice == -1) return;
        if (choice == -2) {
            std::cout << "请输入数字选项。\n";
            continue;
        }

        switch (choice) {
        case 1: {
            std::string inputText;
            std::string classId;
            if (!readLine("成绩导入文件路径：", inputText)) return;
            if (!readLine("班级编号（留空表示全部学生）：", classId)) return;
            std::size_t count = 0;
            std::string error;
            if (reportService_.importGrades(std::filesystem::u8path(inputText), classId,
                                            user.id(), count, error)) {
                std::cout << "批量导入成功，共导入 " << count << " 条成绩。\n";
            } else {
                std::cout << "批量导入失败：" << error << '\n';
            }
            break;
        }
        case 2: {
            std::string classId;
            std::string outputText;
            if (!readLine("班级编号（留空导出全部班级）：", classId)) return;
            if (!readLine("导出目录（默认 exports）：", outputText)) return;
            if (outputText.empty()) outputText = "exports";

            std::vector<std::filesystem::path> allFiles;
            std::vector<std::string> errors;
            if (classId.empty()) {
                for (const auto& entry : store_.classes()) {
                    std::vector<std::filesystem::path> files;
                    std::string error;
                    if (reportService_.exportClassReports(entry.first, std::filesystem::u8path(outputText),
                                                          user.id(), files, error)) {
                        allFiles.insert(allFiles.end(), files.begin(), files.end());
                    } else {
                        errors.push_back("班级 " + entry.first + "：" + error);
                    }
                }
            } else {
                std::vector<std::filesystem::path> files;
                std::string error;
                if (reportService_.exportClassReports(classId, std::filesystem::u8path(outputText),
                                                      user.id(), files, error)) {
                    allFiles = files;
                } else {
                    errors.push_back(error);
                }
            }
            for (const auto& file : allFiles) std::cout << "  " << file.u8string() << '\n';
            for (const auto& message : errors) std::cout << "导出失败：" << message << '\n';
            if (allFiles.empty() && errors.empty()) std::cout << "没有可导出的班级。\n";
            break;
        }
        case 3: {
            std::string outputText;
            if (!readLine("导出目录（默认 exports）：", outputText)) return;
            if (outputText.empty()) outputText = "exports";
            std::filesystem::path written;
            std::string error;
            if (reportService_.exportLogs(std::filesystem::u8path(outputText), LogFilter{},
                                          user.id(), written, error)) {
                std::cout << "导出成功：" << written.u8string() << '\n';
            } else {
                std::cout << "导出失败：" << error << '\n';
            }
            break;
        }
        case 0:
            return;
        default:
            std::cout << "无效选项。\n";
            break;
        }
    }
}

void ConsoleApp::configureGradeStats(const User& user) {
    gradeStats_.setStudentsProvider([this] {
        std::vector<group18::StudentInfo> result;
        for (const auto& [id, student] : store_.students()) {
            result.push_back(group18::StudentInfo{student.id(), student.name(), student.classId()});
        }
        return result;
    });
    gradeStats_.setCoursesProvider([this] {
        std::vector<group18::CourseInfo> result;
        for (const auto& [id, course] : store_.courses()) {
            result.push_back(group18::CourseInfo{course.id, course.name, course.credit});
        }
        return result;
    });
    gradeStats_.setClassNameProvider([this](const std::string& classId) {
        const SchoolClass* item = store_.findClass(classId);
        return item ? item->name : classId;
    });
    gradeStats_.setStudentAccessProvider([this, user](const std::string& studentId) {
        if (user.role() == Role::Admin) return true;
        const Student* student = store_.findStudent(studentId);
        if (!student) return false;
        if (user.role() == Role::Student) return user.id() == studentId;
        const Teacher* teacher = store_.findTeacher(user.id());
        return teacher && teacher->managedClassId() == student->classId();
    });
    gradeStats_.setClassAccessProvider([this, user](const std::string& classId) {
        if (user.role() == Role::Admin) return true;
        if (user.role() == Role::Teacher) {
            const Teacher* teacher = store_.findTeacher(user.id());
            return teacher && teacher->managedClassId() == classId;
        }
        const Student* student = store_.findStudent(user.id());
        return student && student->classId() == classId;
    });
    gradeStats_.setLogSink([this, user](const std::string& action, const std::string& detail) {
        log_.log(user.id(), roleToString(user.role()), action, detail);
    });
    std::string error;
    if (!gradeStats_.load(&error)) {
        std::cout << "加载成绩统计数据失败：" << error << '\n';
    }
}

bool ConsoleApp::chooseClassForStats(std::string& classId) const {
    if (store_.classes().empty()) {
        std::cout << "暂无班级。\n";
        return false;
    }
    std::vector<std::string> ids;
    std::cout << "班级列表：\n";
    for (const auto& item : store_.classes()) {
        ids.push_back(item.first);
        std::cout << "  " << ids.size() << ". " << item.second.name << "（" << item.first << "）\n";
    }
    while (true) {
        const int choice = readChoice();
        if (choice == -1) return false;
        if (choice == -2) {
            std::cout << "请输入数字选项。\n";
            continue;
        }
        if (choice == 0) return false;
        if (choice >= 1 && choice <= static_cast<int>(ids.size())) {
            classId = ids[static_cast<std::size_t>(choice - 1)];
            return true;
        }
        std::cout << "无效选项。\n";
    }
}

void ConsoleApp::runClassStatsMenu(const User& user, const std::string& classId) {
    configureGradeStats(user);
    group18::GradeStatsConsole statsUi(gradeStats_);
    while (true) {
        std::cout << "\n--- 排名与统计（" << classId << "）---\n"
                  << "1. 排名\n"
                  << "2. 班级统计与图表\n"
                  << "0. 返回\n";
        const int choice = readChoice();
        if (choice == -1) return;
        if (choice == -2) {
            std::cout << "请输入数字选项。\n";
            continue;
        }
        if (choice == 0) return;
        if (choice == 1) {
            log_.log(user.id(), roleToString(user.role()), "查看班级排名", classId);
            statsUi.rankingPrompt(classId);
        } else if (choice == 2) {
            log_.log(user.id(), roleToString(user.role()), "查看班级统计", classId);
            statsUi.classStatisticsPrompt(classId);
        } else {
            std::cout << "无效选项。\n";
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
