#include "group18/grade_stats.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace group18;

namespace {

namespace fs = std::filesystem;

int failures = 0;

void check(bool condition, const std::string& name) {
    std::cout << (condition ? "[PASS] " : "[FAIL] ") << name << "\n";
    if (!condition) ++failures;
}

bool closeTo(double a, double b, double tolerance = 1e-6) {
    return std::fabs(a - b) <= tolerance;
}

const CourseScore* findCourse(const StudentReport& report, const std::string& courseId) {
    for (const auto& course : report.courses)
        if (course.courseId == courseId) return &course;
    return nullptr;
}

std::string readFile(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return "";
    return std::string((std::istreambuf_iterator<char>(in)),
                       std::istreambuf_iterator<char>());
}

} // namespace

int main() {
    const fs::path dir = fs::current_path() / "test_grade_stats_data";
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir, ec);

    try {
        GradeStatsService stats(dir.u8string());

        const std::vector<StudentInfo> students = {
            {"S001", "张三", "C01"},
            {"S002", "李四", "C01"},
            {"S003", "王五", "C01"},
            {"S004", "赵六", "C01"},
            {"S005", "孙七", "C02"}
        };
        const std::vector<CourseInfo> courses = {
            {"C101", "高等数学", 4.0},
            {"C102", "大学英语", 2.0},
            {"C103", "大学物理", 3.0}
        };

        std::set<std::string> readableStudents;
        std::set<std::string> readableClasses;
        std::vector<std::pair<std::string, std::string>> logs;

        stats.setStudentsProvider([&] { return students; });
        stats.setCoursesProvider([&] { return courses; });
        stats.setStudentAccessProvider([&](const std::string& id) {
            return readableStudents.count(id) != 0;
        });
        stats.setClassAccessProvider([&](const std::string& id) {
            return readableClasses.count(id) != 0;
        });
        stats.setClassNameProvider([](const std::string& id) {
            if (id == "C01") return std::string("计算机2601班");
            if (id == "C02") return std::string("计算机2602班");
            return id;
        });
        stats.setLogSink([&](const std::string& action, const std::string& detail) {
            logs.push_back({action, detail});
        });

        auto setAdmin = [&] {
            readableStudents = {"S001", "S002", "S003", "S004", "S005"};
            readableClasses = {"C01", "C02"};
        };
        auto setTeacherC01 = [&] {
            readableStudents = {"S001", "S002", "S003", "S004"};
            readableClasses = {"C01"};
        };
        auto setStudentS001 = [&] {
            readableStudents = {"S001"};
            readableClasses = {"C01"};
        };

        setAdmin();
        std::string error;

        // 1. 录入与校验。
        check(stats.setGrade("S001", "C101", 95.0, &error), "录入 S001 高数 95");
        check(stats.setGrade("S001", "C102", 70.0, &error), "录入 S001 英语 70");
        check(stats.setGrade("S002", "C101", 81.5, &error), "录入 S002 高数 81.5");
        check(stats.setGrade("S002", "C102", 60.0, &error), "录入 S002 英语 60");
        check(stats.setGrade("S003", "C101", 58.0, &error), "录入 S003 高数 58");
        check(stats.setGrade("S003", "C102", 80.0, &error), "录入 S003 英语 80");
        check(stats.setGrade("S005", "C101", 73.0, &error), "录入 S005 高数 73");

        error.clear();
        check(!stats.setGrade("S001", "C101", -1.0, &error) &&
                  error.find("0-100") != std::string::npos,
              "拒绝负成绩");
        error.clear();
        check(!stats.setGrade("S001", "C101", 101.0, &error) &&
                  error.find("0-100") != std::string::npos,
              "拒绝超过 100 的成绩");
        error.clear();
        check(!stats.setGrade("S001", "C101",
                              std::numeric_limits<double>::quiet_NaN(), &error),
              "拒绝 NaN");
        error.clear();
        check(!stats.setGrade("S001", "C101",
                              std::numeric_limits<double>::infinity(), &error),
              "拒绝无穷大");
        error.clear();
        check(!stats.setGrade("S999", "C101", 80.0, &error) &&
                  error.find("无权访问") != std::string::npos,
              "拒绝不存在或无权访问的学生");
        error.clear();
        check(!stats.setGrade("S001", "C999", 80.0, &error) &&
                  error.find("科目不存在") != std::string::npos,
              "拒绝不存在的科目");

        StudentReport report;
        check(stats.studentReport("S001", report, &error) &&
                  findCourse(report, "C101") != nullptr &&
                  findCourse(report, "C101")->score == 95.0,
              "非法录入不改变已有成绩");

        check(stats.setGrade("S001", "C101", 96.0, &error), "修改 S001 高数成绩");
        check(stats.studentReport("S001", report, &error) &&
                  findCourse(report, "C101") != nullptr &&
                  findCourse(report, "C101")->score == 96.0,
              "修改后成绩为 96");
        check(stats.setGrade("S001", "C101", 95.0, &error), "恢复 S001 高数为 95");
        bool sawInsert = false;
        bool sawModify = false;
        for (const auto& entry : logs) {
            if (entry.first == "录入成绩") sawInsert = true;
            if (entry.first == "修改成绩") sawModify = true;
        }
        check(sawInsert && sawModify, "录入和修改成绩都写入日志回调");

        // 2. 权限边界。
        setStudentS001();
        check(stats.studentReport("S001", report, &error), "学生可以查询本人成绩");
        error.clear();
        check(!stats.studentReport("S002", report, &error) &&
                  error.find("无权限") != std::string::npos,
              "学生不能查询他人成绩");
        error.clear();
        check(!stats.setGrade("S002", "C101", 88.0, &error) &&
                  error.find("无权访问") != std::string::npos,
              "学生不能修改他人成绩");

        setTeacherC01();
        std::vector<StudentInfo> classStudents;
        check(stats.listClassStudents("C01", classStudents, &error) &&
                  classStudents.size() == 4,
              "班主任可以查看本班学生");
        error.clear();
        check(!stats.setGrade("S005", "C101", 90.0, &error) &&
                  error.find("无权访问") != std::string::npos,
              "班主任不能修改外班学生成绩");
        error.clear();
        ClassStatistics deniedStats;
        check(!stats.classStatistics("C02", deniedStats, &error) &&
                  error.find("无权限") != std::string::npos,
              "班主任不能查看外班统计");

        setAdmin();

        // 3. 排名（同分同名次；无成绩不参与）。
        std::vector<RankRow> rows;
        check(stats.rankClass("C01", RankMode::Total, "", false, rows, &error),
              "生成 C01 总分排名");
        check(rows.size() == 3 && rows[0].studentId == "S001" &&
                  rows[0].rank == 1 && closeTo(rows[0].value, 165.0),
              "总分排名第一为 S001（165）");
        check(rows.size() == 3 &&
                  std::none_of(rows.begin(), rows.end(),
                               [](const RankRow& row) { return row.studentId == "S004"; }) &&
                  rows[2].studentId == "S003" && rows[2].rank == 3,
              "无成绩学生不参与总分排名");

        check(stats.rankClass("C01", RankMode::Average, "", false, rows, &error),
              "生成 C01 平均分排名");
        check(rows.size() == 3 && rows[0].studentId == "S001" &&
                  closeTo(rows[0].value, 82.5) && rows[1].studentId == "S002" &&
                  closeTo(rows[1].value, 70.75) && rows[2].studentId == "S003" &&
                  closeTo(rows[2].value, 69.0),
              "平均分排名顺序与数值正确");

        check(stats.rankClass("C01", RankMode::SingleCourse, "C101", false,
                              rows, &error),
              "生成 C01 高数单科排名");
        check(rows.size() == 3 && rows[0].studentId == "S001" &&
                  rows[0].rank == 1 && rows[2].studentId == "S003" &&
                  rows[2].rank == 3,
              "单科排名只包含已录入该科成绩的学生");

        check(stats.rankClass("C01", RankMode::SingleCourse, "C101", true,
                              rows, &error),
              "生成 C01 高数升序展示");
        check(rows.size() == 3 && rows[0].studentId == "S003" &&
                  rows[0].value == 58.0 && rows[0].rank == 1 &&
                  rows[2].studentId == "S001" && rows[2].rank == 3,
              "升序时按低到高排序并依次编号");

        check(stats.setGrade("S003", "C101", 81.5, &error),
              "临时设置 S003 与 S002 同分");
        check(stats.rankClass("C01", RankMode::SingleCourse, "C101", false,
                              rows, &error) &&
                  rows.size() == 3 && rows[0].studentId == "S001" &&
                  rows[0].rank == 1 && rows[1].studentId == "S002" &&
                  rows[1].rank == 2 && rows[2].studentId == "S003" &&
                  rows[2].rank == 2,
              "同分同名次并按学号排序");
        check(stats.setGrade("S003", "C101", 58.0, &error),
              "恢复 S003 高数为 58");

        check(stats.rankClass("C01", RankMode::SingleCourse, "C103", false,
                              rows, &error) &&
                  rows.empty(),
              "无成绩的单科排名为空");
        error.clear();
        check(!stats.rankClass("C01", RankMode::SingleCourse, "C999", false,
                               rows, &error) &&
                  error.find("课程不存在") != std::string::npos,
              "单科排名拒绝不存在的课程");

        // 4. 班级统计。
        ClassStatistics classStats;
        check(stats.classStatistics("C01", classStats, &error),
              "生成 C01 班级统计");
        check(classStats.className == "计算机2601班" && classStats.studentCount == 4 &&
                  classStats.gradedCount == 6 && classStats.hasGrades,
              "班级统计人数与成绩记录数正确");
        check(closeTo(classStats.average, 444.5 / 6.0) &&
                  classStats.highest == 95.0 && classStats.lowest == 58.0,
              "班级总体平均分、最高分、最低分正确");
        check(classStats.passCount == 5 && classStats.failCount == 1 &&
                  closeTo(classStats.passRate, 100.0 * 5.0 / 6.0),
              "班级及格人数与及格率正确");
        check(classStats.distribution == std::array<int, 5>{1, 1, 1, 2, 1},
              "班级分数段分布正确");
        check(classStats.courses.size() == 3 &&
                  classStats.courses[0].courseId == "C101" &&
                  classStats.courses[0].gradedCount == 3 &&
                  classStats.courses[0].studentCount == 4 &&
                  closeTo(classStats.courses[0].average, 234.5 / 3.0) &&
                  classStats.courses[0].passCount == 2 &&
                  classStats.courses[0].failCount == 1 &&
                  classStats.courses[0].distribution ==
                      std::array<int, 5>{1, 0, 0, 1, 1},
              "高数单科统计正确");
        check(classStats.courses[1].courseId == "C102" &&
                  classStats.courses[1].gradedCount == 3 &&
                  classStats.courses[1].passCount == 3 &&
                  closeTo(classStats.courses[1].passRate, 100.0) &&
                  classStats.courses[1].distribution ==
                      std::array<int, 5>{0, 1, 1, 1, 0},
              "英语单科统计正确");
        check(!classStats.courses[2].hasGrades &&
                  classStats.courses[2].courseId == "C103",
              "未录入成绩的课程显示为暂无成绩");

        // 5. 学生成绩查询与学业统计。
        check(stats.studentReport("S001", report, &error),
              "查询 S001 个人成绩与统计");
        check(report.student.name == "张三" && report.gradedCount == 2 &&
                  closeTo(report.total, 165.0) && closeTo(report.average, 82.5),
              "S001 总分与平均分正确");
        check(closeTo(report.gpa, (4.0 * 4.0 + 2.0 * 2.0) / 6.0),
              "S001 学分加权绩点正确");
        check(report.classStudentCount == 3 && report.totalRank == 1 &&
                  report.averageRank == 1,
              "S001 班级总分、平均分排名正确");
        check(report.courses.size() == 2 &&
                  report.courses[0].courseId == "C101" &&
                  report.courses[0].rank == 1 && report.courses[0].rankTotal == 3,
              "S001 高数单科名次正确");
        check(report.courses.size() >= 2 && report.courses[1].courseId == "C102" &&
                  report.courses[1].score == 70.0 && report.courses[1].rank == 2 &&
                  report.courses[1].rankTotal == 3,
              "S001 英语单科名次正确");

        check(stats.studentReport("S004", report, &error),
              "查询无成绩学生 S004");
        check(report.gradedCount == 0 && report.total == 0.0 &&
                  report.gpa == 0.0 && report.totalRank == 0 &&
                  report.averageRank == 0 && report.classStudentCount == 3,
              "无成绩学生不参与排名");
        check(stats.studentReport("S005", report, &error),
              "查询 C02 学生 S005");
        check(report.classStudentCount == 1 && report.totalRank == 1 &&
                  report.averageRank == 1 && closeTo(report.gpa, 2.3),
              "C02 单个学生的排名与绩点正确");

        // 6. 写入文件后的重新读取。
        GradeStatsService reloaded(dir.u8string());
        reloaded.setStudentsProvider([&] { return students; });
        reloaded.setCoursesProvider([&] { return courses; });
        reloaded.setStudentAccessProvider([](const std::string&) { return true; });
        reloaded.setClassAccessProvider([](const std::string&) { return true; });
        check(reloaded.load(&error), "重新读取 grades.txt 成功");
        StudentReport reloadedReport;
        check(reloaded.studentReport("S001", reloadedReport, &error) &&
                  findCourse(reloadedReport, "C101") != nullptr &&
                  findCourse(reloadedReport, "C101")->score == 95.0,
              "成绩在重新加载后保持");
        check(readFile(dir / "grades.txt").find("S001|C101|95.000000") !=
                  std::string::npos,
              "grades.txt 成绩按 to_string 文本格式写入");

        // 7. 未配置权限时默认拒绝。
        GradeStatsService noAuth((dir / "no_auth").u8string());
        noAuth.setStudentsProvider([&] { return students; });
        noAuth.setCoursesProvider([&] { return courses; });
        error.clear();
        check(!noAuth.setGrade("S001", "C101", 90.0, &error) &&
                  error.find("无权访问") != std::string::npos,
              "未配置权限时默认拒绝录入");
        error.clear();
        StudentReport noAuthReport;
        check(!noAuth.studentReport("S001", noAuthReport, &error) &&
                  error.find("无权限") != std::string::npos,
              "未配置权限时默认拒绝查询");
        error.clear();
        check(!noAuth.rankClass("C01", RankMode::Total, "", false, rows, &error) &&
                  error.find("无权限") != std::string::npos,
              "未配置权限时默认拒绝排名");

        fs::remove_all(dir, ec);
        std::cout << "\n总计失败项：" << failures << "\n";
        return failures == 0 ? 0 : 1;
    } catch (const std::exception& exception) {
        std::cerr << "Grade stats test failed: " << exception.what() << "\n";
        fs::remove_all(dir, ec);
        return 1;
    }
}
