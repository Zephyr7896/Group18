#pragma once

#include "sms/Models.hpp"
#include "sms/service/LogService.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace sms {

class DataStore;
class AuthService;

struct GradeLine {
    std::string courseId;
    std::string courseName;
    double credit = 0.0;
    double score = 0.0;
};

struct GradeSummary {
    std::vector<GradeLine> lines;
    double total = 0.0;
    double average = 0.0;
    double gpa = 0.0;
};

class StudentService {
public:
    StudentService(DataStore& store, AuthService& auth);

    const Student* profile(const std::string& studentId) const;
    GradeSummary grades(const std::string& studentId) const;
    std::vector<LogEntry> loginHistory(const std::string& studentId, std::size_t limit = 20) const;

private:
    DataStore& store_;
    AuthService& auth_;
};

} // namespace sms
