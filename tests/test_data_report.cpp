#include "sms/storage/DataStore.hpp"
#include "sms/service/LogService.hpp"
#include "sms/service/AuthService.hpp"
#include "sms/service/AdminService.hpp"
#include "sms/service/ReportService.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

void expect(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

std::string readAll(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot read " + path.u8string());
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return buffer.str();
}

void writeAll(const std::filesystem::path& path, const std::string& content) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) throw std::runtime_error("cannot write " + path.u8string());
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    if (!out) throw std::runtime_error("cannot write " + path.u8string());
}

std::string replaceFirst(std::string text, const std::string& from, const std::string& to) {
    const std::size_t pos = text.find(from);
    if (pos == std::string::npos) throw std::runtime_error("fixture text not found: " + from);
    return text.replace(pos, from.size(), to);
}

} // namespace

int main() {
    namespace fs = std::filesystem;
    const fs::path root = fs::current_path() / "group18_data_report_data";
    const fs::path validationRoot = fs::current_path() / "group18_validation_data";
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::remove_all(validationRoot, ec);

    try {
        // 1. 数据层：登录锁定字段持久化。
        sms::DataStore store(root);
        std::string error;
        expect(store.loadOrCreate(error), "load demo data");
        expect(store.users().size() == 8 && store.students().size() == 5
                   && store.teachers().size() == 2 && store.grades().size() == 15,
               "demo data counts");
        sms::User* adminUser = store.findUser("admin");
        expect(adminUser != nullptr, "demo admin exists");
        adminUser->setFailedAttempts(2);
        adminUser->setLocked(true);
        expect(store.save(error), "save lock fields");
        sms::DataStore lockReload(root);
        expect(lockReload.load(error), "reload lock fields");
        expect(lockReload.findUser("admin")->failedAttempts() == 2
                   && lockReload.findUser("admin")->locked(),
               "login lock fields persisted");
        adminUser->setFailedAttempts(0);
        adminUser->setLocked(false);
        expect(store.save(error), "reset lock fields");

        // 2. 启动校验：检查格式、范围和跨表引用。
        const fs::path classCase = validationRoot / "class";
        sms::DataStore classSeed(classCase);
        expect(classSeed.loadOrCreate(error), "seed class validation case");
        const fs::path studentsPath = classCase / "students.txt";
        const std::string originalStudents = readAll(studentsPath);
        writeAll(studentsPath, replaceFirst(originalStudents, "|C01|", "|NOPE|"));
        sms::DataStore classBad(classCase);
        expect(!classBad.load(error) && error.find("students.txt") != std::string::npos
                   && error.find("NOPE") != std::string::npos,
               "startup validation rejects missing class reference");
        writeAll(studentsPath, originalStudents);
        sms::DataStore classGood(classCase);
        expect(classGood.load(error), "valid data loads after fix");

        // 2.1 只缺 users.txt 但其他核心文件存在时，必须报错且不能覆盖已有数据。
        const fs::path missingUsersCase = validationRoot / "missing_users";
        sms::DataStore missingUsersSeed(missingUsersCase);
        expect(missingUsersSeed.loadOrCreate(error), "seed missing users case");
        const fs::path missingUsersStudentsPath = missingUsersCase / "students.txt";
        const fs::path missingUsersGradesPath = missingUsersCase / "grades.txt";
        const std::string beforeMissingUsersStudents = readAll(missingUsersStudentsPath);
        const std::string beforeMissingUsersGrades = readAll(missingUsersGradesPath);
        fs::remove(missingUsersCase / "users.txt");
        sms::DataStore missingUsers(missingUsersCase);
        expect(!missingUsers.loadOrCreate(error)
                   && error.find("users.txt") != std::string::npos
                   && error.find("拒绝") != std::string::npos,
               "missing users.txt with other core files is rejected");
        expect(readAll(missingUsersStudentsPath) == beforeMissingUsersStudents,
               "missing users.txt does not overwrite students data");
        expect(readAll(missingUsersGradesPath) == beforeMissingUsersGrades,
               "missing users.txt does not overwrite grades data");
        expect(!fs::exists(missingUsersCase / "users.txt"),
               "missing users.txt is not silently recreated");

        const fs::path gradeCase = validationRoot / "grade";
        sms::DataStore gradeSeed(gradeCase);
        expect(gradeSeed.loadOrCreate(error), "seed grade validation case");
        const fs::path gradesPath = gradeCase / "grades.txt";
        const std::string originalGrades = readAll(gradesPath);
        writeAll(gradesPath, replaceFirst(originalGrades, "S2026001|C101|92", "S2026001|C101|999"));
        sms::DataStore gradeBad(gradeCase);
        expect(!gradeBad.load(error) && error.find("grades.txt") != std::string::npos
                   && error.find("成绩非法") != std::string::npos,
               "startup validation rejects out-of-range score");

        // 3. 登录、登录记录分离和操作日志检索。
        sms::LogService log(root / "logs.txt");
        sms::AuthService auth(store, log);
        std::string loginError;
        expect(auth.login("admin", "admin123", loginError).has_value(), "admin login");
        expect(!auth.login("admin", "wrong", loginError).has_value(), "wrong password rejected");
        expect(auth.login("S2026001", "student123", loginError).has_value(), "student login");
        expect(!auth.loginHistory("admin", 10).empty(), "admin login history");
        expect(fs::exists(log.loginLogFile()), "separate login log file");

        // 3.1 登录失败三次锁定（C1）。
        const fs::path lockCase = validationRoot / "login_lock";
        sms::DataStore lockStore(lockCase);
        expect(lockStore.loadOrCreate(error), "seed login lock case");
        sms::LogService lockLog(lockCase / "logs.txt");
        sms::AuthService lockAuth(lockStore, lockLog);
        std::string lockError;
        for (int attempt = 0; attempt < 3; ++attempt) {
            expect(!lockAuth.login("S2026001", "wrong", lockError).has_value(),
                   "wrong password attempt rejected");
        }
        expect(lockStore.findUser("S2026001")->failedAttempts() == 3
                   && lockStore.findUser("S2026001")->locked(),
               "account locked after three failures");
        expect(!lockAuth.login("S2026001", "student123", lockError).has_value()
                   && lockError.find("锁定") != std::string::npos,
               "locked account rejects correct password");
        sms::DataStore lockAuthReload(lockCase);
        expect(lockAuthReload.load(error), "reload locked account state");
        expect(lockAuthReload.findUser("S2026001")->locked()
                   && lockAuthReload.findUser("S2026001")->failedAttempts() == 3,
               "lockout state persists across restart");
        expect(!lockAuth.login("S2026002", "wrong", lockError).has_value(),
               "second student wrong password rejected");
        expect(lockAuth.login("S2026002", "student123", lockError).has_value(),
               "second student login succeeds");
        expect(lockStore.findUser("S2026002")->failedAttempts() == 0,
               "successful login resets failed attempts");

        // 3.2 管理员账号管理：解锁、禁用/启用、重置密码、新增、删除和服务层权限。
        sms::AdminService lockAdmin(lockStore, lockLog);
        std::string adminError;
        expect(lockAdmin.unlockAccount("admin", "S2026001", adminError),
               "admin unlocks account");
        expect(lockAuth.login("S2026001", "student123", lockError).has_value(),
               "unlocked account logs in");
        expect(!lockAdmin.clearLogs("S2026001", adminError),
               "student cannot clear logs");
        expect(!lockAdmin.setAccountEnabled("S2026001", "S2026002", false, adminError),
               "student cannot manage accounts");
        expect(lockAdmin.setAccountEnabled("admin", "S2026002", false, adminError),
               "admin disables account");
        expect(!lockAuth.login("S2026002", "student123", lockError).has_value(),
               "disabled account is rejected");
        expect(lockAdmin.setAccountEnabled("admin", "S2026002", true, adminError),
               "admin enables account");
        expect(lockAdmin.resetPassword("admin", "S2026002", "newpass123", adminError),
               "admin resets password");
        expect(lockAuth.login("S2026002", "newpass123", lockError).has_value(),
               "new password works after reset");
        expect(lockAdmin.addAccount("admin", "newadmin", sms::Role::Admin, "admin456", adminError),
               "admin adds admin account");
        expect(lockAuth.login("newadmin", "admin456", lockError).has_value(),
               "new admin account can log in");
        expect(!lockAdmin.removeAccount("admin", "admin", adminError),
               "admin cannot delete self");
        expect(!lockAdmin.setAccountEnabled("admin", "admin", false, adminError),
               "admin cannot disable self");
        expect(lockAdmin.removeAccount("admin", "newadmin", adminError),
               "admin removes another admin account");
        expect(!lockAdmin.addAccount("admin", "S9999999", sms::Role::Student, "pass123", adminError),
               "student account requires existing profile");
        expect(lockAdmin.removeAccount("admin", "S2026002", adminError),
               "admin removes student account");
        expect(lockStore.findUser("S2026002") == nullptr
                   && lockStore.findStudent("S2026002") == nullptr
                   && lockStore.findGrade("S2026002", "C101") == nullptr,
               "student account/profile/grades removed together");
        expect(lockAdmin.removeAccount("admin", "T002", adminError),
               "admin removes teacher account");
        expect(lockStore.findUser("T002") == nullptr
                   && lockStore.findTeacher("T002") == nullptr
                   && lockStore.findClass("C02")->headTeacherId.empty(),
               "teacher account/profile removed and class head cleared");
        sms::DataStore lockReloadAfterTeacher(lockCase);
        expect(lockReloadAfterTeacher.load(adminError),
               "data remains valid after teacher removal");

        sms::LogFilter adminLogFilter;
        adminLogFilter.userId = "admin";
        expect(!log.search(adminLogFilter).empty(), "log search by user");

        sms::ReportService report(store, log, root);
        fs::path studentFile;
        expect(report.exportStudentReport("S2026001", "", root / "exports", "S2026001",
                                          studentFile, error),
               "student report export");
        expect(fs::exists(studentFile), "student report exists");
        const std::string studentName = studentFile.filename().u8string();
        expect(studentName.find("学生成绩单") != std::string::npos
                   && studentName.find("S2026001") != std::string::npos,
               "student report naming");
        const std::string studentContent = readAll(studentFile);
        expect(studentContent.find("总分：256.0") != std::string::npos
                   && studentContent.find("绩点：") != std::string::npos,
               "student report summary");

        fs::path filteredFile;
        expect(report.exportStudentReport("S2026001", "C101", root / "exports", "S2026001",
                                          filteredFile, error),
               "single-course report export");
        expect(readAll(filteredFile).find("成绩范围：课程 C101") != std::string::npos,
               "single-course report filter");

        std::vector<fs::path> classFiles;
        expect(report.exportClassReports("C01", root / "exports", "T001", classFiles, error),
               "class report export");
        expect(classFiles.size() == 4, "class report file count");
        bool hasInfo = false;
        bool hasGrades = false;
        bool hasRanking = false;
        bool hasStats = false;
        for (const auto& file : classFiles) {
            expect(fs::exists(file), "class report file exists");
            const std::string name = file.filename().u8string();
            hasInfo |= name.find("班级学生信息") != std::string::npos;
            hasGrades |= name.find("班级成绩单") != std::string::npos;
            hasRanking |= name.find("班级排名表") != std::string::npos;
            hasStats |= name.find("班级统计报表") != std::string::npos;
            if (name.find("班级统计报表") != std::string::npos) {
                const std::string content = readAll(file);
                expect(content.find("E101") != std::string::npos
                           && content.find("75.0%") != std::string::npos,
                       "class statistics content");
            }
            if (name.find("班级排名表") != std::string::npos) {
                expect(readAll(file).find("总分名次") != std::string::npos, "ranking content");
            }
        }
        expect(hasInfo && hasGrades && hasRanking && hasStats, "all four class report types");

        // 3.3 排名报表不包含未录入任何成绩的学生。
        const fs::path noGradeCase = validationRoot / "no_grade_ranking";
        sms::DataStore noGradeStore(noGradeCase);
        expect(noGradeStore.loadOrCreate(error), "seed no-grade ranking case");
        noGradeStore.users().emplace(
            "S2026006",
            sms::User("S2026006", sms::AuthService::hashPassword("S2026006", "student123"),
                      "无成绩", sms::Role::Student, true));
        noGradeStore.students().emplace(
            "S2026006",
            sms::Student("S2026006", "无成绩", "男", 2026, "C01", "13800001006", "none@example.com"));
        expect(noGradeStore.save(error), "add no-grade student");
        sms::LogService noGradeLog(noGradeCase / "logs.txt");
        sms::ReportService noGradeReport(noGradeStore, noGradeLog, noGradeCase);
        std::vector<fs::path> noGradeFiles;
        expect(noGradeReport.exportClassReports("C01", noGradeCase / "exports", "T001",
                                                noGradeFiles, error),
               "export class reports with no-grade student");
        bool foundRanking = false;
        for (const auto& file : noGradeFiles) {
            const std::string name = file.filename().u8string();
            if (name.find("班级排名表") != std::string::npos) {
                foundRanking = true;
                expect(readAll(file).find("S2026006") == std::string::npos,
                       "no-grade student is excluded from ranking report");
            }
        }
        expect(foundRanking, "ranking report exists");

        fs::path logFile;
        sms::LogFilter exportFilter;
        exportFilter.userId = "admin";
        expect(report.exportLogs(root / "exports", exportFilter, "admin", logFile, error),
               "log export");
        expect(fs::exists(logFile) && logFile.filename().u8string().find("操作日志") != std::string::npos,
               "log export naming");
        expect(readAll(logFile).find("admin") != std::string::npos, "log export content");

        // 清空操作日志后，独立的登录历史仍然保留。
        expect(log.clear(error), "clear operation logs");
        expect(log.readAll().empty(), "operation logs cleared");
        expect(!auth.loginHistory("admin", 10).empty(), "login history survives clear");

        // 4. 批量导入成绩：先全量校验，失败时不写入。
        const fs::path importOk = root / "import_ok.txt";
        writeAll(importOk, "studentId|courseId|score\nS2026001|C101|95\nS2026002|C101|81.5\n");
        std::size_t imported = 0;
        expect(report.importGrades(importOk, "C01", "T001", imported, error),
               "valid batch import");
        expect(imported == 2 && store.findGrade("S2026001", "C101")->score == 95.0
                   && store.findGrade("S2026002", "C101")->score == 81.5,
               "imported grades applied");

        const fs::path importWrongClass = root / "import_wrong_class.txt";
        writeAll(importWrongClass, "S2026005|C101|80\n");
        imported = 0;
        expect(!report.importGrades(importWrongClass, "C01", "T001", imported, error)
                   && imported == 0 && error.find("不属于班级") != std::string::npos,
               "batch import rejects another class");
        expect(store.findGrade("S2026005", "C101")->score == 73.0, "rejected import did not change data");

        const fs::path importBadScore = root / "import_bad_score.txt";
        writeAll(importBadScore, "S2026001|C101|101\n");
        imported = 0;
        expect(!report.importGrades(importBadScore, "C01", "T001", imported, error)
                   && imported == 0 && error.find("成绩非法") != std::string::npos,
               "batch import rejects out-of-range score");
        expect(store.findGrade("S2026001", "C101")->score == 95.0,
               "invalid import did not change data");

        sms::LogFilter importFilter;
        importFilter.action = "批量导入成绩";
        expect(!log.search(importFilter).empty(), "batch import logged");

        // 4.1 服务层二次权限校验。
        std::vector<fs::path> forbiddenFiles;
        expect(!report.exportClassReports("C02", root / "forbidden_exports", "T001",
                                          forbiddenFiles, error)
                   && error.find("权限") != std::string::npos,
               "teacher cannot export another class");
        fs::path forbiddenFile;
        expect(!report.exportStudentReport("S2026002", "", root / "forbidden_exports",
                                           "S2026001", forbiddenFile, error)
                   && error.find("权限") != std::string::npos,
               "student cannot export another student");
        expect(!report.exportLogs(root / "forbidden_exports", sms::LogFilter{}, "T001",
                                  forbiddenFile, error)
                   && error.find("管理员") != std::string::npos,
               "teacher cannot export logs");
        expect(!report.backupData("S2026001", root / "forbidden_backup", error)
                   && error.find("管理员") != std::string::npos,
               "student cannot backup");
        expect(!report.restoreData("S2026001", root / "forbidden_backup", error)
                   && error.find("管理员") != std::string::npos,
               "student cannot restore");
        expect(!report.importGrades(importOk, "C02", "T001", imported, error)
                   && error.find("本班") != std::string::npos,
               "teacher cannot import another class");

        // 5. 备份与恢复。
        const fs::path backupDir = root / "backup_case";
        expect(report.backupData("admin", backupDir, error), "backup data");
        expect(fs::exists(backupDir / "backup_manifest.txt")
                   && fs::exists(backupDir / "users.txt")
                   && fs::exists(backupDir / "logs.txt"),
               "backup contents");
        store.findGrade("S2026001", "C101")->score = 99.0;
        expect(store.save(error), "modify after backup");
        expect(report.restoreData("admin", backupDir, error), "restore data");
        expect(store.findGrade("S2026001", "C101")->score == 95.0,
               "restore reverts modified grade");
        expect(!log.search(importFilter).empty(), "restored logs are readable");

        const fs::path badBackup = root / "backup_bad";
        fs::copy(backupDir, badBackup, fs::copy_options::recursive, ec);
        expect(!ec, "copy backup for corruption test");
        const fs::path badGrades = badBackup / "grades.txt";
        writeAll(badGrades, replaceFirst(readAll(badGrades), "S2026001|C101|95", "S2026001|C101|999"));
        expect(!report.restoreData("admin", badBackup, error)
                   && error.find("grades.txt") != std::string::npos,
               "corrupt backup rejected");
        expect(store.findGrade("S2026001", "C101")->score == 95.0,
               "failed restore keeps current data");

        fs::remove_all(root, ec);
        fs::remove_all(validationRoot, ec);
        std::cout << "Group18 data/report tests passed.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Data/report test failed: " << error.what() << "\n";
        std::error_code cleanupError;
        fs::remove_all(root, cleanupError);
        fs::remove_all(validationRoot, cleanupError);
        return 1;
    }
}
