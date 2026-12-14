#pragma once

#include "sms/Models.hpp"
#include "sms/service/LogService.hpp"

#include <string>
#include <vector>

namespace sms {

class DataStore;

class TeacherService {
public:
    TeacherService(DataStore& store, LogService& log);

    const Teacher* teacher(const std::string& teacherId) const;
    std::vector<Student> classStudents(const std::string& teacherId) const;
    std::vector<Student> searchClassStudents(const std::string& teacherId,
                                             const std::string& keyword) const;
    std::vector<GradeRecord> classGrades(const std::string& teacherId) const;
    bool setGrade(const std::string& teacherId, const std::string& studentId,
                  const std::string& courseId, double score, std::string& error);

private:
    DataStore& store_;
    LogService& log_;
};

} // namespace sms
