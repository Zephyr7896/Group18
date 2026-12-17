#include "sms/service/TeacherService.hpp"

#include "sms/storage/DataStore.hpp"

#include <cctype>
#include <cmath>
#include <sstream>

namespace sms {
namespace {

std::string lowerAscii(std::string text) {
    for (char& ch : text) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return text;
}

bool containsIgnoreCase(const std::string& text, const std::string& keyword) {
    return lowerAscii(text).find(lowerAscii(keyword)) != std::string::npos;
}

} // namespace

TeacherService::TeacherService(DataStore& store, LogService& log) : store_(store), log_(log) {}

const Teacher* TeacherService::teacher(const std::string& teacherId) const {
    return store_.findTeacher(teacherId);
}

std::vector<Student> TeacherService::classStudents(const std::string& teacherId) const {
    std::vector<Student> result;
    const Teacher* owner = store_.findTeacher(teacherId);
    if (!owner) return result;
    for (const auto& [id, student] : store_.students()) {
        if (student.classId() == owner->managedClassId()) result.push_back(student);
    }
    return result;
}

std::vector<Student> TeacherService::searchClassStudents(const std::string& teacherId,
                                                         const std::string& keyword) const {
    const auto all = classStudents(teacherId);
    if (keyword.empty()) return all;
    std::vector<Student> result;
    for (const auto& student : all) {
        if (containsIgnoreCase(student.id(), keyword) || containsIgnoreCase(student.name(), keyword)) {
            result.push_back(student);
        }
    }
    return result;
}

std::vector<GradeRecord> TeacherService::classGrades(const std::string& teacherId) const {
    std::vector<GradeRecord> result;
    const Teacher* owner = store_.findTeacher(teacherId);
    if (!owner) return result;
    for (const auto& grade : store_.grades()) {
        const Student* student = store_.findStudent(grade.studentId);
        if (student && student->classId() == owner->managedClassId()) result.push_back(grade);
    }
    return result;
}

bool TeacherService::setGrade(const std::string& teacherId, const std::string& studentId,
                              const std::string& courseId, double score, std::string& error) {
    const User* actor = store_.findUser(teacherId);
    if (!actor || actor->role() != Role::Teacher || !actor->enabled() || actor->locked()) {
        error = "操作者不是可用的教师账号";
        return false;
    }
    const Teacher* owner = store_.findTeacher(teacherId);
    if (!owner) {
        error = "教师档案不存在";
        return false;
    }
    Student* student = store_.findStudent(studentId);
    if (!student) {
        error = "学生不存在";
        return false;
    }
    if (student->classId() != owner->managedClassId()) {
        error = "只能修改本班学生的成绩";
        return false;
    }
    if (!store_.findCourse(courseId)) {
        error = "课程不存在";
        return false;
    }
    if (!std::isfinite(score) || score < 0.0 || score > 100.0) {
        error = "成绩必须在 0 到 100 之间";
        return false;
    }

    GradeRecord* existing = store_.findGrade(studentId, courseId);
    const bool isNew = (existing == nullptr);
    const double oldScore = isNew ? 0.0 : existing->score;
    if (isNew) {
        store_.grades().push_back(GradeRecord{studentId, courseId, score});
    } else {
        existing->score = score;
    }

    std::string saveError;
    if (!store_.save(saveError)) {
        if (isNew) {
            store_.grades().pop_back();
        } else {
            store_.findGrade(studentId, courseId)->score = oldScore;
        }
        error = "保存成绩失败：" + saveError;
        return false;
    }

    std::ostringstream detail;
    detail << studentId << ' ' << courseId << '=' << score;
    log_.log(teacherId, "teacher", isNew ? "录入成绩" : "修改成绩", detail.str());
    return true;
}

} // namespace sms
