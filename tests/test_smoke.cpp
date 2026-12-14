#include "sms/storage/DataStore.hpp"
#include "sms/service/LogService.hpp"
#include "sms/service/AuthService.hpp"
#include "sms/service/StudentService.hpp"
#include "sms/service/TeacherService.hpp"
#include "sms/service/ReportService.hpp"

#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {

void expect(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

} // namespace

int main() {
    namespace fs = std::filesystem;
    const fs::path root = fs::current_path() / "group18_smoke_data";
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root, ec);

    try {
        sms::DataStore store(root);
        std::string error;
        expect(store.loadOrCreate(error), "load demo data");
        expect(store.users().size() == 8, "demo users count");
        expect(store.students().size() == 5, "demo students count");
        expect(store.teachers().size() == 2, "demo teachers count");
        expect(store.grades().size() == 15, "demo grades count");

        sms::LogService log(root / "logs.txt");
        sms::AuthService auth(store, log);
        std::string loginError;
        const auto admin = auth.login("admin", "admin123", loginError);
        expect(admin.has_value() && admin->role() == sms::Role::Admin, "admin login");
        expect(!auth.login("admin", "wrong", loginError).has_value(), "wrong password rejected");
        const auto student = auth.login("S2026001", "student123", loginError);
        expect(student.has_value() && student->role() == sms::Role::Student, "student login");

        sms::StudentService studentService(store, auth);
        const auto summary = studentService.grades("S2026001");
        expect(summary.lines.size() == 3, "student has three grades");
        expect(summary.total == 256.0, "student total score");
        expect(!studentService.loginHistory("S2026001", 10).empty(), "login history");

        sms::TeacherService teacherService(store, log);
        expect(teacherService.classStudents("T001").size() == 4, "teacher class size");
        expect(!teacherService.setGrade("T001", "S2026001", "C101", 101.0, error),
               "score above 100 rejected");
        expect(!teacherService.setGrade("T001", "S2026005", "C101", 80.0, error),
               "teacher cannot edit another class");
        expect(teacherService.setGrade("T001", "S2026002", "C101", 80.0, error),
               "teacher can edit own class");
        expect(store.findGrade("S2026002", "C101")->score == 80.0, "grade updated");

        sms::DataStore reloaded(root);
        expect(reloaded.loadOrCreate(error), "reload data");
        expect(reloaded.findGrade("S2026002", "C101")->score == 80.0, "grade persisted");

        sms::ReportService report(store, log, root);
        const fs::path backupDir = root / "backup_test";
        expect(report.backupData("admin", backupDir, error), "backup data");
        expect(fs::exists(backupDir / "users.txt"), "backup contains users.txt");

        fs::remove_all(root, ec);
        std::cout << "Group18 smoke tests passed.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Smoke test failed: " << error.what() << "\n";
        fs::remove_all(root, ec);
        return 1;
    }
}
