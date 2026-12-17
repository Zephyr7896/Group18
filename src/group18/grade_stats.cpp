#include "group18/grade_stats.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace group18 {
namespace {

namespace fs = std::filesystem;

std::string trim(const std::string& value) {
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    const auto last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1);
}

std::vector<std::string> splitFields(const std::string& line, char separator = '|') {
    std::vector<std::string> fields;
    std::string field;
    std::istringstream in(line);
    while (std::getline(in, field, separator)) fields.push_back(field);
    if (!line.empty() && line.back() == separator) fields.emplace_back();
    return fields;
}

std::string scoreForLog(double score) {
    std::ostringstream out;
    out << std::fixed << std::setprecision(1) << score;
    return out.str();
}

std::string formatNumber(double value, int precision) {
    std::ostringstream out;
    out << std::fixed << std::setprecision(precision) << value;
    return out.str();
}

int scoreBand(double score) {
    if (score < 60.0) return 0;
    if (score < 70.0) return 1;
    if (score < 80.0) return 2;
    if (score < 90.0) return 3;
    return 4;
}

bool sameScore(double left, double right) {
    return std::fabs(left - right) < 1e-9;
}

// 按分数从高到低排序（同分按学号排序），同分同名次，返回目标学生名次。
std::size_t rankOf(std::vector<std::pair<std::string, double>> items,
                   const std::string& target) {
    std::sort(items.begin(), items.end(), [](const auto& a, const auto& b) {
        if (!sameScore(a.second, b.second)) return a.second > b.second;
        return a.first < b.first;
    });
    std::size_t rank = 0;
    double previous = 0.0;
    bool hasPrevious = false;
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (!hasPrevious || !sameScore(items[i].second, previous)) {
            rank = i + 1;
            previous = items[i].second;
            hasPrevious = true;
        }
        if (items[i].first == target) return rank;
    }
    return 0;
}

struct Aggregate {
    int count = 0;
    double sum = 0.0;
    int pass = 0;
    int fail = 0;
    bool has = false;
    double highest = 0.0;
    double lowest = 0.0;
    std::array<int, 5> distribution{};

    void add(double score) {
        if (!has) {
            highest = lowest = score;
            has = true;
        } else {
            highest = std::max(highest, score);
            lowest = std::min(lowest, score);
        }
        ++count;
        sum += score;
        if (score >= 60.0) ++pass;
        else ++fail;
        ++distribution[static_cast<std::size_t>(scoreBand(score))];
    }

    double average() const { return count == 0 ? 0.0 : sum / count; }
    double passRate() const { return count == 0 ? 0.0 : 100.0 * pass / count; }
};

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

double readDouble(const std::string& prompt, double low, double high) {
    for (;;) {
        const std::string value = ask(prompt);
        try {
            std::size_t used = 0;
            const double result = std::stod(value, &used);
            if (used == value.size() && std::isfinite(result) &&
                result >= low && result <= high)
                return result;
        } catch (...) {}
        std::cout << "输入无效，请输入 " << low << " 到 " << high << " 之间的数值。\n";
    }
}

void printRankRows(const std::vector<RankRow>& rows,
                   const std::string& valueTitle) {
    if (rows.empty()) {
        std::cout << "暂无可排名成绩。\n";
        return;
    }
    std::cout << "\n名次\t学号\t姓名\t" << valueTitle << "\n";
    for (const auto& row : rows) {
        std::cout << row.rank << "\t" << row.studentId << "\t" << row.name
                  << "\t" << formatNumber(row.value, 1) << "\n";
    }
}

void printClassStatistics(const ClassStatistics& stats) {
    std::cout << "\n班级学情统计：" << stats.className << "（" << stats.classId
              << "）\n学生人数：" << stats.studentCount << "\n";
    if (stats.hasGrades) {
        std::cout << "成绩记录数：" << stats.gradedCount
                  << "  平均分：" << formatNumber(stats.average, 2)
                  << "  最高分：" << formatNumber(stats.highest, 1)
                  << "  最低分：" << formatNumber(stats.lowest, 1) << "\n";
        std::cout << "及格人数：" << stats.passCount
                  << "  不及格人数：" << stats.failCount
                  << "  及格率：" << formatNumber(stats.passRate, 1) << "%\n";
    }
    for (const auto& course : stats.courses) {
        std::cout << "\n科目：" << course.courseName << "（" << course.courseId
                  << "）\n";
        if (!course.hasGrades) {
            std::cout << "已录入人数：0\n"
                         "平均分：暂无  最高分：暂无  最低分：暂无  及格率：暂无\n";
            continue;
        }
        std::cout << "已录入人数：" << course.gradedCount << "\n";
        std::cout << "平均分：" << formatNumber(course.average, 2)
                  << "  最高分：" << formatNumber(course.highest, 1)
                  << "  最低分：" << formatNumber(course.lowest, 1) << "\n";
        std::cout << "及格人数：" << course.passCount
                  << "  不及格人数：" << course.failCount
                  << "  及格率：" << formatNumber(course.passRate, 1) << "%\n";
    }

    const int total = stats.passCount + stats.failCount;
    std::cout << "\n成绩分布饼图（全科已录入成绩，P=及格，F=不及格）\n";
    if (total > 0) {
        const double pi = std::acos(-1.0);
        const double passAngle = 2.0 * pi * stats.passCount / total;
        for (int row = 0; row <= 16; ++row) {
            for (int col = 0; col <= 32; ++col) {
                const double x = (col - 16) / 8.0;
                const double y = (8 - row) / 8.0;
                if (x * x + y * y > 1.0) {
                    std::cout << ' ';
                    continue;
                }
                double angle = std::atan2(y, x);
                if (angle < 0) angle += 2.0 * pi;
                std::cout << (angle < passAngle ? 'P' : 'F');
            }
            std::cout << "\n";
        }
        std::cout << "及格：" << stats.passCount << "（"
                  << formatNumber(100.0 * stats.passCount / total, 1) << "%）  不及格："
                  << stats.failCount << "（"
                  << formatNumber(100.0 * stats.failCount / total, 1) << "%）\n";
    } else {
        std::cout << "暂无成绩，无法绘图。\n";
    }

    std::cout << "\n分数段柱状图（每个 # 代表一条成绩，最多显示 50 个）\n";
    static const std::array<std::string, 5> labels = {
        "0-59", "60-69", "70-79", "80-89", "90-100"
    };
    for (std::size_t i = 0; i < labels.size(); ++i) {
        const int count = stats.distribution[i];
        std::cout << std::left << std::setw(8) << labels[i]
                  << std::string(static_cast<std::size_t>(std::min(50, count)), '#')
                  << " " << count << "\n";
    }
}

void printStudentReport(const StudentReport& report) {
    std::cout << "\n学号：" << report.student.id << "  姓名：" << report.student.name
              << "  班级：" << report.student.classId << "\n";
    std::cout << "科目\t成绩\t学分\t班级名次\n";
    for (const auto& course : report.courses) {
        std::cout << course.courseName << "\t" << scoreForLog(course.score) << "\t"
                  << formatNumber(course.credits, 1) << "\t" << course.rank << " / "
                  << course.rankTotal << "\n";
    }
    std::cout << "总分：" << formatNumber(report.total, 1)
              << "  平均分：" << formatNumber(report.average, 1)
              << "  绩点：" << formatNumber(report.gpa, 2) << "\n";
    if (report.gradedCount == 0) {
        std::cout << "暂无成绩记录，未参与班级总分/平均分排名。\n";
    } else {
        std::cout << "班级总分排名：" << report.totalRank << " / " << report.classStudentCount
                  << "  班级平均分排名：" << report.averageRank << " / "
                  << report.classStudentCount << "\n";
    }
}

} // namespace

GradeStatsService::GradeStatsService(std::string dataDir)
    : dataDir_(dataDir.empty() ? "data" : std::move(dataDir)) {
    load(nullptr);
}

void GradeStatsService::setLogSink(LogSink sink) { logSink_ = std::move(sink); }
void GradeStatsService::setStudentsProvider(StudentsProvider provider) {
    studentsProvider_ = std::move(provider);
}
void GradeStatsService::setCoursesProvider(CoursesProvider provider) {
    coursesProvider_ = std::move(provider);
}
void GradeStatsService::setStudentAccessProvider(StudentAccessProvider provider) {
    studentAccessProvider_ = std::move(provider);
}
void GradeStatsService::setClassAccessProvider(ClassAccessProvider provider) {
    classAccessProvider_ = std::move(provider);
}
void GradeStatsService::setClassNameProvider(ClassNameProvider provider) {
    classNameProvider_ = std::move(provider);
}

bool GradeStatsService::load(std::string* error) {
    grades_.clear();
    const fs::path dir = fs::u8path(dataDir_);
    const fs::path file = dir / "grades.txt";
    std::error_code ec;
    if (!dataDir_.empty()) fs::create_directories(dir, ec);
    if (ec) {
        if (error) *error = "无法创建数据目录：" + dir.u8string() + "（" + ec.message() + "）";
        return false;
    }

    std::ifstream in(file, std::ios::binary);
    if (!in) return true;

    std::string line;
    while (std::getline(in, line)) {
        if (line.empty()) continue;
        auto fields = splitFields(line);
        if (fields.size() < 3) continue;
        try {
            const double score = std::stod(fields[2]);
            if (score < 0.0 || score > 100.0) continue;
            auto it = std::find_if(grades_.begin(), grades_.end(),
                [&](const GradeRecord& record) {
                    return record.studentId == fields[0] &&
                           record.courseId == fields[1];
                });
            if (it != grades_.end()) it->score = score;
            else grades_.push_back({fields[0], fields[1], score});
        } catch (...) {
            // 格式不正确的行跳过。
        }
    }
    return true;
}

bool GradeStatsService::save(std::string* error) const {
    const fs::path dir = fs::u8path(dataDir_);
    const fs::path file = dir / "grades.txt";
    std::error_code ec;
    if (!dataDir_.empty()) fs::create_directories(dir, ec);
    if (ec) {
        if (error) *error = "无法创建数据目录：" + dir.u8string() + "（" + ec.message() + "）";
        return false;
    }

    std::vector<GradeRecord> sorted = grades_;
    std::sort(sorted.begin(), sorted.end(), [](const GradeRecord& a, const GradeRecord& b) {
        if (a.studentId != b.studentId) return a.studentId < b.studentId;
        return a.courseId < b.courseId;
    });

    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (!out) {
        if (error) *error = "无法写入成绩文件：" + file.u8string();
        return false;
    }
    for (const auto& record : sorted) {
        out << record.studentId << '|' << record.courseId << '|'
            << std::to_string(record.score) << '\n';
    }
    if (!out) {
        if (error) *error = "写入成绩文件失败：" + file.u8string();
        return false;
    }
    return true;
}

bool GradeStatsService::setGrade(const std::string& studentId,
                                 const std::string& courseId,
                                 double score, std::string* error) {
    if (!canReadStudent(studentId)) {
        if (error) *error = "学生不存在或无权访问。";
        return false;
    }

    std::vector<CourseInfo> courses;
    std::string providerError;
    if (!getCourses(courses, &providerError)) {
        if (error) *error = providerError;
        return false;
    }
    const bool courseExists = std::any_of(courses.begin(), courses.end(),
        [&](const CourseInfo& course) { return course.id == courseId; });
    if (!courseExists) {
        if (error) *error = "科目不存在。";
        return false;
    }
    if (!std::isfinite(score) || score < 0.0 || score > 100.0) {
        if (error) *error = "成绩必须在 0-100 之间。";
        return false;
    }

    auto it = std::find_if(grades_.begin(), grades_.end(), [&](const GradeRecord& record) {
        return record.studentId == studentId && record.courseId == courseId;
    });
    const bool existed = it != grades_.end();
    const double oldScore = existed ? it->score : 0.0;
    if (existed) it->score = score;
    else grades_.push_back({studentId, courseId, score});

    std::string saveError;
    if (!save(&saveError)) {
        if (existed) {
            for (auto& record : grades_) {
                if (record.studentId == studentId && record.courseId == courseId) {
                    record.score = oldScore;
                    break;
                }
            }
        } else {
            grades_.pop_back();
        }
        if (error) *error = saveError;
        return false;
    }

    log(existed ? "修改成绩" : "录入成绩",
        studentId + " " + courseId + " " + scoreForLog(score));
    return true;
}

bool GradeStatsService::rankClass(const std::string& classId, RankMode mode,
                                  const std::string& courseId, bool ascending,
                                  std::vector<RankRow>& rows,
                                  std::string* error) const {
    rows.clear();
    if (!canReadClass(classId)) {
        if (error) *error = "无权限查看该班级排名。";
        return false;
    }

    std::vector<StudentInfo> allStudents;
    if (!getStudents(allStudents, error)) return false;

    if (mode == RankMode::SingleCourse) {
        if (courseId.empty()) {
            if (error) *error = "单科排名需要指定课程。";
            return false;
        }
        std::vector<CourseInfo> courses;
        if (!getCourses(courses, error)) return false;
        const bool found = std::any_of(courses.begin(), courses.end(),
            [&](const CourseInfo& course) { return course.id == courseId; });
        if (!found) {
            if (error) *error = "课程不存在：" + courseId;
            return false;
        }
    }

    std::map<std::string, std::map<std::string, double>> byStudent;
    for (const auto& record : grades_)
        byStudent[record.studentId][record.courseId] = record.score;

    struct Entry {
        std::string studentId;
        std::string name;
        double value = 0.0;
    };
    std::vector<Entry> entries;
    for (const auto& student : allStudents) {
        if (student.classId != classId) continue;
        auto gradeIt = byStudent.find(student.id);
        double value = 0.0;
        if (mode == RankMode::SingleCourse) {
            if (gradeIt == byStudent.end()) continue;
            auto courseIt = gradeIt->second.find(courseId);
            if (courseIt == gradeIt->second.end()) continue;
            value = courseIt->second;
        } else {
            double total = 0.0;
            int count = 0;
            if (gradeIt != byStudent.end()) {
                for (const auto& item : gradeIt->second) {
                    total += item.second;
                    ++count;
                }
            }
            if (count == 0) continue;
            value = mode == RankMode::Total ? total : total / count;
        }
        entries.push_back({student.id, student.name, value});
    }

    // 降序/升序排序；同分按学号排序，并赋予相同名次。
    std::sort(entries.begin(), entries.end(), [&](const Entry& a, const Entry& b) {
        if (!sameScore(a.value, b.value)) return ascending ? a.value < b.value : a.value > b.value;
        return a.studentId < b.studentId;
    });
    rows.reserve(entries.size());
    std::size_t rank = 0;
    double previous = 0.0;
    bool hasPrevious = false;
    for (std::size_t i = 0; i < entries.size(); ++i) {
        if (!hasPrevious || !sameScore(entries[i].value, previous)) {
            rank = i + 1;
            previous = entries[i].value;
            hasPrevious = true;
        }
        rows.push_back({rank, entries[i].studentId, entries[i].name, entries[i].value});
    }
    return true;
}

bool GradeStatsService::classStatistics(const std::string& classId,
                                        ClassStatistics& statistics,
                                        std::string* error) const {
    statistics = ClassStatistics{};
    statistics.classId = classId;
    statistics.className = classDisplayName(classId);
    if (!canReadClass(classId)) {
        if (error) *error = "无权限查看该班级统计。";
        return false;
    }

    std::vector<StudentInfo> allStudents;
    std::vector<CourseInfo> courses;
    if (!getStudents(allStudents, error)) return false;
    if (!getCourses(courses, error)) return false;

    std::map<std::string, bool> inClass;
    for (const auto& student : allStudents)
        if (student.classId == classId) inClass[student.id] = true;
    statistics.studentCount = static_cast<int>(inClass.size());

    std::map<std::string, CourseStatistics> courseStats;
    for (const auto& course : courses) {
        CourseStatistics item;
        item.courseId = course.id;
        item.courseName = course.name;
        item.credits = course.credits;
        item.studentCount = statistics.studentCount;
        courseStats[course.id] = item;
    }

    Aggregate overall;
    std::map<std::string, Aggregate> courseAggregates;
    for (const auto& record : grades_) {
        if (!inClass.count(record.studentId)) continue;
        overall.add(record.score);
        if (courseStats.count(record.courseId))
            courseAggregates[record.courseId].add(record.score);
    }

    for (auto& item : courseStats) {
        item.second.studentCount = statistics.studentCount;
        auto aggregateIt = courseAggregates.find(item.first);
        if (aggregateIt == courseAggregates.end()) continue;
        const Aggregate& aggregate = aggregateIt->second;
        CourseStatistics& course = item.second;
        course.gradedCount = aggregate.count;
        course.passCount = aggregate.pass;
        course.failCount = aggregate.fail;
        course.hasGrades = aggregate.has;
        course.average = aggregate.average();
        course.highest = aggregate.highest;
        course.lowest = aggregate.lowest;
        course.passRate = aggregate.passRate();
        course.distribution = aggregate.distribution;
    }
    statistics.courses.reserve(courseStats.size());
    for (const auto& item : courseStats) statistics.courses.push_back(item.second);

    if (overall.has) {
        statistics.gradedCount = overall.count;
        statistics.passCount = overall.pass;
        statistics.failCount = overall.fail;
        statistics.hasGrades = true;
        statistics.average = overall.average();
        statistics.highest = overall.highest;
        statistics.lowest = overall.lowest;
        statistics.passRate = overall.passRate();
        statistics.distribution = overall.distribution;
    }
    return true;
}

bool GradeStatsService::studentReport(const std::string& studentId,
                                      StudentReport& report,
                                      std::string* error) const {
    report = StudentReport{};
    if (!canReadStudent(studentId)) {
        if (error) *error = "无权限查看该学生的成绩。";
        return false;
    }

    std::vector<StudentInfo> allStudents;
    std::vector<CourseInfo> courses;
    if (!getStudents(allStudents, error)) return false;
    if (!getCourses(courses, error)) return false;

    auto targetIt = std::find_if(allStudents.begin(), allStudents.end(),
        [&](const StudentInfo& student) { return student.id == studentId; });
    if (targetIt == allStudents.end()) {
        if (error) *error = "学生不存在：" + studentId;
        return false;
    }
    const StudentInfo target = *targetIt;
    report.student = target;

    std::map<std::string, CourseInfo> courseMap;
    for (const auto& course : courses) courseMap[course.id] = course;

    std::map<std::string, std::map<std::string, double>> byStudent;
    for (const auto& record : grades_)
        byStudent[record.studentId][record.courseId] = record.score;

    std::vector<StudentInfo> peers;
    for (const auto& student : allStudents)
        if (student.classId == target.classId) peers.push_back(student);
    if (std::none_of(peers.begin(), peers.end(),
                     [&](const StudentInfo& student) { return student.id == studentId; }))
        peers.push_back(target);

    std::vector<std::pair<std::string, double>> totalItems;
    std::vector<std::pair<std::string, double>> averageItems;
    for (const auto& peer : peers) {
        double total = 0.0;
        int count = 0;
        auto gradeIt = byStudent.find(peer.id);
        if (gradeIt != byStudent.end()) {
            for (const auto& item : gradeIt->second) {
                total += item.second;
                ++count;
            }
        }
        if (count == 0) continue;
        totalItems.push_back({peer.id, total});
        averageItems.push_back({peer.id, total / count});
    }
    report.classStudentCount = static_cast<int>(totalItems.size());
    report.totalRank = rankOf(totalItems, studentId);
    report.averageRank = rankOf(averageItems, studentId);

    auto targetGrades = byStudent.find(studentId);
    double total = 0.0;
    double weightedPoints = 0.0;
    double creditSum = 0.0;
    int gradedCount = 0;
    if (targetGrades != byStudent.end()) {
        for (const auto& item : targetGrades->second) {
            const std::string& courseId = item.first;
            CourseInfo course;
            course.id = courseId;
            course.name = courseId;
            course.credits = 1.0;
            auto courseIt = courseMap.find(courseId);
            if (courseIt != courseMap.end()) course = courseIt->second;
            const double credits = course.credits;

            std::vector<std::pair<std::string, double>> courseItems;
            for (const auto& peer : peers) {
                auto peerGrades = byStudent.find(peer.id);
                if (peerGrades == byStudent.end()) continue;
                auto courseGrade = peerGrades->second.find(courseId);
                if (courseGrade == peerGrades->second.end()) continue;
                courseItems.push_back({peer.id, courseGrade->second});
            }

            CourseScore row;
            row.courseId = courseId;
            row.courseName = course.name;
            row.credits = credits;
            row.score = item.second;
            row.rank = rankOf(courseItems, studentId);
            row.rankTotal = courseItems.size();
            report.courses.push_back(row);

            total += item.second;
            weightedPoints += gpaPoint(item.second) * credits;
            creditSum += credits;
            ++gradedCount;
        }
    }
    std::sort(report.courses.begin(), report.courses.end(),
        [](const CourseScore& a, const CourseScore& b) { return a.courseId < b.courseId; });

    report.gradedCount = gradedCount;
    report.total = total;
    report.average = gradedCount == 0 ? 0.0 : total / gradedCount;
    report.gpa = creditSum != 0.0 ? weightedPoints / creditSum : 0.0;
    return true;
}

bool GradeStatsService::listClassStudents(const std::string& classId,
                                          std::vector<StudentInfo>& students,
                                          std::string* error) const {
    students.clear();
    if (!canReadClass(classId)) {
        if (error) *error = "无权限查看该班级学生。";
        return false;
    }
    std::vector<StudentInfo> all;
    if (!getStudents(all, error)) return false;
    for (const auto& student : all)
        if (student.classId == classId) students.push_back(student);
    std::sort(students.begin(), students.end(),
        [](const StudentInfo& a, const StudentInfo& b) { return a.id < b.id; });
    return true;
}

bool GradeStatsService::listCourses(std::vector<CourseInfo>& courses,
                                    std::string* error) const {
    return getCourses(courses, error);
}

double GradeStatsService::gpaPoint(double score) {
    if (score >= 90.0) return 4.0;
    if (score >= 85.0) return 3.7;
    if (score >= 82.0) return 3.3;
    if (score >= 78.0) return 3.0;
    if (score >= 75.0) return 2.7;
    if (score >= 72.0) return 2.3;
    if (score >= 68.0) return 2.0;
    if (score >= 64.0) return 1.5;
    if (score >= 60.0) return 1.0;
    return 0.0;
}

bool GradeStatsService::getStudents(std::vector<StudentInfo>& students,
                                    std::string* error) const {
    if (!studentsProvider_) {
        if (error) *error = "未配置学生数据源（studentsProvider）。";
        return false;
    }
    try {
        students = studentsProvider_();
    } catch (const std::exception& exception) {
        if (error) *error = std::string("读取学生数据失败：") + exception.what();
        return false;
    }
    std::sort(students.begin(), students.end(),
        [](const StudentInfo& a, const StudentInfo& b) { return a.id < b.id; });
    return true;
}

bool GradeStatsService::getCourses(std::vector<CourseInfo>& courses,
                                   std::string* error) const {
    if (!coursesProvider_) {
        if (error) *error = "未配置课程数据源（coursesProvider）。";
        return false;
    }
    try {
        courses = coursesProvider_();
    } catch (const std::exception& exception) {
        if (error) *error = std::string("读取课程数据失败：") + exception.what();
        return false;
    }
    std::sort(courses.begin(), courses.end(),
        [](const CourseInfo& a, const CourseInfo& b) { return a.id < b.id; });
    return true;
}

bool GradeStatsService::canReadStudent(const std::string& studentId) const {
    return studentAccessProvider_ && studentAccessProvider_(studentId);
}

bool GradeStatsService::canReadClass(const std::string& classId) const {
    return classAccessProvider_ && classAccessProvider_(classId);
}

std::string GradeStatsService::classDisplayName(const std::string& classId) const {
    if (classNameProvider_) {
        try {
            const std::string name = classNameProvider_(classId);
            if (!name.empty()) return name;
        } catch (...) {}
    }
    return classId;
}

void GradeStatsService::log(const std::string& action,
                            const std::string& detail) const {
    if (!logSink_) return;
    try {
        logSink_(action, detail);
    } catch (...) {}
}

void GradeStatsConsole::gradeManagementPrompt(const std::string& classId) {
    for (;;) {
        std::cout << "\n成绩管理（" << classId
                  << "）：1. 查看学生成绩  2. 录入/修改成绩  0. 返回\n";
        const int choice = readInt("选择：", 0, 2);
        if (choice == 0) return;
        std::string error;

        if (choice == 1) {
            std::vector<StudentInfo> students;
            if (!service_.listClassStudents(classId, students, &error)) {
                std::cout << error << "\n";
                continue;
            }
            if (students.empty()) {
                std::cout << "该班暂无学生。\n";
                continue;
            }
            std::cout << "学生列表：\n";
            for (std::size_t i = 0; i < students.size(); ++i)
                std::cout << "  " << i + 1 << ". " << students[i].name << "（"
                          << students[i].id << "）\n";
            const int index = readInt("序号：", 1, static_cast<int>(students.size())) - 1;
            StudentReport report;
            if (service_.studentReport(students[static_cast<std::size_t>(index)].id,
                                       report, &error))
                printStudentReport(report);
            else
                std::cout << error << "\n";
        } else {
            std::vector<StudentInfo> students;
            std::vector<CourseInfo> courses;
            if (!service_.listClassStudents(classId, students, &error)) {
                std::cout << error << "\n";
                continue;
            }
            if (students.empty()) {
                std::cout << "该班暂无学生。\n";
                continue;
            }
            if (!service_.listCourses(courses, &error)) {
                std::cout << error << "\n";
                continue;
            }
            if (courses.empty()) {
                std::cout << "暂无课程。\n";
                continue;
            }
            std::cout << "学生列表：\n";
            for (std::size_t i = 0; i < students.size(); ++i)
                std::cout << "  " << i + 1 << ". " << students[i].name << "（"
                          << students[i].id << "）\n";
            const int studentIndex =
                readInt("序号：", 1, static_cast<int>(students.size())) - 1;
            std::cout << "课程列表：\n";
            for (std::size_t i = 0; i < courses.size(); ++i)
                std::cout << "  " << i + 1 << ". " << courses[i].id << "  "
                          << courses[i].name << "\n";
            const int courseIndex =
                readInt("序号：", 1, static_cast<int>(courses.size())) - 1;
            const StudentInfo& student = students[static_cast<std::size_t>(studentIndex)];
            const CourseInfo& course = courses[static_cast<std::size_t>(courseIndex)];
            const double score = readDouble("成绩（0-100）：", 0.0, 100.0);
            if (service_.setGrade(student.id, course.id, score, &error))
                std::cout << "成绩已保存。\n";
            else
                std::cout << error << "\n";
        }
    }
}

void GradeStatsConsole::rankingPrompt(const std::string& classId) {
    bool ascending = false;
    for (;;) {
        std::cout << "\n排名（" << classId << "）：1. 总分排名  2. 平均分排名  3. 单科排名  "
                     "4. 切换排序方向  0. 返回\n";
        std::cout << "当前排序方向：" << (ascending ? "升序（低到高）" : "降序（高到低）")
                  << "\n";
        const int choice = readInt("选择：", 0, 4);
        if (choice == 0) return;
        if (choice == 4) {
            ascending = !ascending;
            continue;
        }

        RankMode mode = RankMode::Total;
        std::string courseId;
        std::string title = "总分";
        if (choice == 2) {
            mode = RankMode::Average;
            title = "平均分";
        } else if (choice == 3) {
            mode = RankMode::SingleCourse;
            std::vector<CourseInfo> courses;
            std::string error;
            if (!service_.listCourses(courses, &error)) {
                std::cout << error << "\n";
                continue;
            }
            if (courses.empty()) {
                std::cout << "暂无科目。\n";
                continue;
            }
            for (const auto& course : courses)
                std::cout << "  " << course.id << "  " << course.name << "\n";
            courseId = ask("科目代码：");
            for (const auto& course : courses)
                if (course.id == courseId) title = course.name;
        }

        std::vector<RankRow> rows;
        std::string error;
        if (service_.rankClass(classId, mode, courseId, ascending, rows, &error))
            printRankRows(rows, title);
        else
            std::cout << error << "\n";
    }
}

void GradeStatsConsole::classStatisticsPrompt(const std::string& classId) {
    ClassStatistics statistics;
    std::string error;
    if (!service_.classStatistics(classId, statistics, &error)) {
        std::cout << error << "\n";
        return;
    }
    printClassStatistics(statistics);
}

void GradeStatsConsole::studentReportPrompt(const std::string& studentId) {
    StudentReport report;
    std::string error;
    if (!service_.studentReport(studentId, report, &error)) {
        std::cout << error << "\n";
        return;
    }
    printStudentReport(report);
}

} // namespace group18
