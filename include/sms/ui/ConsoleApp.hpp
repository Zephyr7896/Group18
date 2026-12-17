#pragma once

#include "sms/Models.hpp"
#include "sms/storage/DataStore.hpp"
#include "sms/service/LogService.hpp"
#include "sms/service/AuthService.hpp"
#include "sms/service/StudentService.hpp"
#include "sms/service/TeacherService.hpp"
#include "sms/service/AdminService.hpp"
#include "sms/service/ReportService.hpp"
#include "group18/grade_stats.h"

#include <filesystem>
#include <string>
#include <vector>

namespace sms {

class ConsoleApp {
public:
    explicit ConsoleApp(std::filesystem::path dataDir);
    int run();

private:
    void runStudentMenu(const User& user);
    void runTeacherMenu(const User& user);
    void runAdminMenu(const User& user);
    bool changePassword(const User& user);
    void printLoginHistory(const std::string& userId) const;
    void printLogEntries(const std::vector<LogEntry>& entries) const;
    void handleStudentExport(const User& user);
    void handleTeacherExport(const User& user);
    void handleTeacherImport(const User& user);
    void runLogMenu(const User& user);
    void runBackupMenu(const User& user);
    void runBatchImportExportMenu(const User& user);
    void runAccountManagementMenu(const User& user);
    void configureGradeStats(const User& user);
    void runClassStatsMenu(const User& user, const std::string& classId);
    bool chooseClassForStats(std::string& classId) const;

    static bool readLine(const std::string& prompt, std::string& value);
    static std::string trim(const std::string& text);
    static int readChoice();
    static bool parseDoubleValue(const std::string& text, double& value);

    std::filesystem::path dataDir_;
    DataStore store_;
    LogService log_;
    AuthService auth_;
    StudentService studentService_;
    TeacherService teacherService_;
    AdminService adminService_;
    ReportService reportService_;
    group18::GradeStatsService gradeStats_;
};

} // namespace sms
