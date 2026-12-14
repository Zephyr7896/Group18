#include "sms/Models.hpp"

namespace sms {

std::string roleToString(Role role) {
    switch (role) {
    case Role::Student: return "student";
    case Role::Teacher: return "teacher";
    case Role::Admin: return "admin";
    }
    return "student";
}

Role roleFromString(const std::string& text) {
    if (text == "teacher") return Role::Teacher;
    if (text == "admin") return Role::Admin;
    return Role::Student;
}

User::User(std::string id, std::string passwordHash, std::string name, Role role, bool enabled,
           int failedAttempts, bool locked)
    : id_(std::move(id)),
      passwordHash_(std::move(passwordHash)),
      name_(std::move(name)),
      role_(role),
      enabled_(enabled),
      failedAttempts_(failedAttempts),
      locked_(locked) {}

Person::Person(std::string id, std::string name, std::string gender, std::string phone, std::string email)
    : id_(std::move(id)),
      name_(std::move(name)),
      gender_(std::move(gender)),
      phone_(std::move(phone)),
      email_(std::move(email)) {}

Student::Student(std::string id, std::string name, std::string gender, int grade,
                 std::string classId, std::string phone, std::string email)
    : Person(std::move(id), std::move(name), std::move(gender), std::move(phone), std::move(email)),
      grade_(grade),
      classId_(std::move(classId)) {}

Teacher::Teacher(std::string id, std::string name, std::string gender,
                 std::string managedClassId, std::string phone, std::string email)
    : Person(std::move(id), std::move(name), std::move(gender), std::move(phone), std::move(email)),
      managedClassId_(std::move(managedClassId)) {}

} // namespace sms
