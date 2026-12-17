#ifndef GROUP18_GRADE_STATS_H
#define GROUP18_GRADE_STATS_H

#include <array>
#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace group18 {

// 成绩与统计模块：负责成绩录入与校验、成绩修改、排名、班级统计以及学生成绩与学业
// 统计。学生、课程、班级名称、权限和日志通过回调接入项目的登录和数据层；成绩数据
// 保存在 grades.txt。

struct StudentInfo {
    std::string id;
    std::string name;
    std::string classId;
};

struct CourseInfo {
    std::string id;
    std::string name;
    double credits = 1.0;
};

struct GradeRecord {
    std::string studentId;
    std::string courseId;
    double score = 0.0;
};

// 排名方式：总分、平均分、单科。
enum class RankMode { Total, Average, SingleCourse };

struct RankRow {
    std::size_t rank = 0;
    std::string studentId;
    std::string name;
    double value = 0.0;
};

// 某个学生某一门课程的成绩，以及班级内的单科名次。
struct CourseScore {
    std::string courseId;
    std::string courseName;
    double credits = 1.0;
    double score = 0.0;
    std::size_t rank = 0;
    std::size_t rankTotal = 0;
};

struct CourseStatistics {
    std::string courseId;
    std::string courseName;
    double credits = 1.0;
    int studentCount = 0;
    int gradedCount = 0;
    int passCount = 0;
    int failCount = 0;
    bool hasGrades = false;
    double average = 0.0;
    double highest = 0.0;
    double lowest = 0.0;
    double passRate = 0.0;
    std::array<int, 5> distribution{};
};

struct ClassStatistics {
    std::string classId;
    std::string className;
    int studentCount = 0;
    int gradedCount = 0;
    int passCount = 0;
    int failCount = 0;
    bool hasGrades = false;
    double average = 0.0;
    double highest = 0.0;
    double lowest = 0.0;
    double passRate = 0.0;
    std::array<int, 5> distribution{};
    std::vector<CourseStatistics> courses;
};

struct StudentReport {
    StudentInfo student;
    std::vector<CourseScore> courses;
    int gradedCount = 0;
    double total = 0.0;
    double average = 0.0;
    double gpa = 0.0;
    int classStudentCount = 0; // 参与总分/平均分排名的学生数（未录入成绩者不计入）
    std::size_t totalRank = 0;
    std::size_t averageRank = 0;
};

class GradeStatsService {
public:
    using LogSink = std::function<void(const std::string& action,
                                       const std::string& detail)>;
    using StudentsProvider = std::function<std::vector<StudentInfo>()>;
    using CoursesProvider = std::function<std::vector<CourseInfo>()>;
    using StudentAccessProvider = std::function<bool(const std::string& studentId)>;
    using ClassAccessProvider = std::function<bool(const std::string& classId)>;
    using ClassNameProvider = std::function<std::string(const std::string& classId)>;

    explicit GradeStatsService(std::string dataDir = "data");

    void setLogSink(LogSink sink);
    void setStudentsProvider(StudentsProvider provider);
    void setCoursesProvider(CoursesProvider provider);
    // 查询权限：学生本人、教师本班、管理员全部。
    void setStudentAccessProvider(StudentAccessProvider provider);
    // 排名、班级统计和班级名单的访问权限。
    void setClassAccessProvider(ClassAccessProvider provider);
    void setClassNameProvider(ClassNameProvider provider);

    // 读取 <dataDir>/grades.txt：空行跳过；字段不足或成绩非法的行跳过；
    // 同一学生同一课程重复出现时以最后出现的成绩为准。
    bool load(std::string* error = nullptr);
    // 将成绩写回 grades.txt。
    bool save(std::string* error = nullptr) const;

    // 校验成绩 0-100，已存在则修改，不存在则录入。
    bool setGrade(const std::string& studentId, const std::string& courseId,
                  double score, std::string* error = nullptr);

    // 名次按当前展示顺序编号（降序时最高分为第 1，升序时最低分为第 1）；
    // 同分同名次，同分按学号排序。
    // 总分/平均分只包含至少有一门已录入成绩的学生；单科只包含已录入该科的学生。
    bool rankClass(const std::string& classId, RankMode mode,
                   const std::string& courseId, bool ascending,
                   std::vector<RankRow>& rows, std::string* error = nullptr) const;

    // 统计班级总体和单科数据，并生成分数段分布。
    bool classStatistics(const std::string& classId,
                         ClassStatistics& statistics,
                         std::string* error = nullptr) const;

    // 汇总个人各科成绩、总分、平均分、绩点和班级排名。
    bool studentReport(const std::string& studentId,
                       StudentReport& report,
                       std::string* error = nullptr) const;

    // 班级学生名单（按学号排序）。
    bool listClassStudents(const std::string& classId,
                           std::vector<StudentInfo>& students,
                           std::string* error = nullptr) const;
    // 课程列表（按课程编号排序）。
    bool listCourses(std::vector<CourseInfo>& courses,
                     std::string* error = nullptr) const;

    // 绩点换算：90/85/82/78/75/72/68/64/60 分对应
    // 4.0/3.7/3.3/3.0/2.7/2.3/2.0/1.5/1.0，其余为 0。
    static double gpaPoint(double score);

private:
    bool getStudents(std::vector<StudentInfo>& students,
                     std::string* error) const;
    bool getCourses(std::vector<CourseInfo>& courses,
                    std::string* error) const;
    bool canReadStudent(const std::string& studentId) const;
    bool canReadClass(const std::string& classId) const;
    std::string classDisplayName(const std::string& classId) const;
    void log(const std::string& action, const std::string& detail) const;

    std::string dataDir_;
    std::vector<GradeRecord> grades_;
    LogSink logSink_;
    StudentsProvider studentsProvider_;
    CoursesProvider coursesProvider_;
    StudentAccessProvider studentAccessProvider_;
    ClassAccessProvider classAccessProvider_;
    ClassNameProvider classNameProvider_;
};

// 控制台交互入口：成绩管理、排名、班级统计、学生成绩与统计菜单。
// 本模块聚焦成绩与统计，其他功能由项目其他模块负责。
class GradeStatsConsole {
public:
    explicit GradeStatsConsole(GradeStatsService& service) : service_(service) {}

    void gradeManagementPrompt(const std::string& classId);
    void rankingPrompt(const std::string& classId);
    void classStatisticsPrompt(const std::string& classId);
    void studentReportPrompt(const std::string& studentId);

private:
    GradeStatsService& service_;
};

} // namespace group18

#endif // GROUP18_GRADE_STATS_H
