#include "sms/service/StudentService.hpp"

#include "sms/service/AuthService.hpp"
#include "sms/storage/DataStore.hpp"

#include <algorithm>

namespace sms {
namespace {

double gradePoint(double score) {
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

} // namespace

StudentService::StudentService(DataStore& store, AuthService& auth) : store_(store), auth_(auth) {}

const Student* StudentService::profile(const std::string& studentId) const {
    return store_.findStudent(studentId);
}

GradeSummary StudentService::grades(const std::string& studentId) const {
    GradeSummary summary;
    if (!store_.findStudent(studentId)) return summary;

    for (const auto& grade : store_.grades()) {
        if (grade.studentId != studentId) continue;
        const Course* course = store_.findCourse(grade.courseId);
        if (!course) continue;
        summary.lines.push_back(GradeLine{grade.courseId, course->name, course->credit, grade.score});
        summary.total += grade.score;
    }
    std::sort(summary.lines.begin(), summary.lines.end(),
              [](const GradeLine& left, const GradeLine& right) {
                  return left.courseId < right.courseId;
              });

    if (!summary.lines.empty()) {
        summary.average = summary.total / static_cast<double>(summary.lines.size());
    }

    double creditSum = 0.0;
    double pointSum = 0.0;
    for (const auto& line : summary.lines) {
        creditSum += line.credit;
        pointSum += gradePoint(line.score) * line.credit;
    }
    if (creditSum > 0.0) summary.gpa = pointSum / creditSum;
    return summary;
}

std::vector<LogEntry> StudentService::loginHistory(const std::string& studentId,
                                                   std::size_t limit) const {
    return auth_.loginHistory(studentId, limit);
}

} // namespace sms
