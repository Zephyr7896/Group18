#include "sms/service/StudentService.hpp"

#include "sms/service/AuthService.hpp"
#include "sms/storage/DataStore.hpp"

#include <algorithm>

namespace sms {
namespace {

//成绩换算绩点，小于60就是0绩点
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

//依赖注入，数据仓库和认证服务
StudentService::StudentService(DataStore& store, AuthService& auth) : store_(store), auth_(auth) {}

//查询学生资料，根据学号返回学生指针
const Student* StudentService::profile(const std::string& studentId) const {
    return store_.findStudent(studentId);
}

//学生成绩汇总
GradeSummary StudentService::grades(const std::string& studentId) const {
    GradeSummary summary;
    //找不到学生就空汇总
    if (!store_.findStudent(studentId)) return summary;
   //遍历学生成绩，筛选目标学生的成绩
    for (const auto& grade : store_.grades()) {
        if (grade.studentId != studentId) continue;
        //根据课程id查找学生信息
        const Course* course = store_.findCourse(grade.courseId);
        if (!course) continue;
        //加入明细列表
        summary.lines.push_back(GradeLine{grade.courseId, course->name, course->credit, grade.score});
        summary.total += grade.score;
    }
    //按课程号从小到大排序
    std::sort(summary.lines.begin(), summary.lines.end(),
              [](const GradeLine& left, const GradeLine& right) {
                  return left.courseId < right.courseId;
              });
//算数平均分计算
    if (!summary.lines.empty()) {
        summary.average = summary.total / static_cast<double>(summary.lines.size());
    }
//计算加权 求和（绩点乘学分）除总学分
    double creditSum = 0.0;
    double pointSum = 0.0;
    for (const auto& line : summary.lines) {
        creditSum += line.credit;
        pointSum += gradePoint(line.score) * line.credit;
    }
    if (creditSum > 0.0) summary.gpa = pointSum / creditSum;
    return summary;
}
//登录历史
std::vector<LogEntry> StudentService::loginHistory(const std::string& studentId,
                                                   std::size_t limit) const {
    return auth_.loginHistory(studentId, limit);
}

} // namespace sms
