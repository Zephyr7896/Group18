#pragma once

#include <string>
#include <utility>

namespace sms {

enum class Role { Student, Teacher, Admin };

std::string roleToString(Role role);
Role roleFromString(const std::string& text);

// 登录账号。学生/教师的具体档案放在 Student、Teacher 中，通过相同 id 关联。
class User {
public:
    User() = default;
    User(std::string id, std::string passwordHash, std::string name, Role role, bool enabled = true,
         int failedAttempts = 0, bool locked = false);

    const std::string& id() const noexcept { return id_; }
    const std::string& passwordHash() const noexcept { return passwordHash_; }
    const std::string& name() const noexcept { return name_; }
    Role role() const noexcept { return role_; }
    bool enabled() const noexcept { return enabled_; }
    int failedAttempts() const noexcept { return failedAttempts_; }
    bool locked() const noexcept { return locked_; }

    void setPasswordHash(std::string hash) { passwordHash_ = std::move(hash); }
    void setName(std::string name) { name_ = std::move(name); }
    void setEnabled(bool enabled) { enabled_ = enabled; }
    void setFailedAttempts(int attempts) { failedAttempts_ = attempts; }
    void setLocked(bool locked) { locked_ = locked; }

private:
    std::string id_;
    std::string passwordHash_;
    std::string name_;
    Role role_ = Role::Student;
    bool enabled_ = true;
    // 登录模块使用：数据层负责持久化，具体锁定/解锁逻辑由 AuthService 实现。
    int failedAttempts_ = 0;
    bool locked_ = false;
};

// 学生和教师的公共档案字段。role() 由派生类实现，体现多态。
class Person {
public:
    Person() = default;
    Person(std::string id, std::string name, std::string gender, std::string phone, std::string email);
    virtual ~Person() = default;

    const std::string& id() const noexcept { return id_; }
    const std::string& name() const noexcept { return name_; }
    const std::string& gender() const noexcept { return gender_; }
    const std::string& phone() const noexcept { return phone_; }
    const std::string& email() const noexcept { return email_; }

    void setName(std::string name) { name_ = std::move(name); }
    void setGender(std::string gender) { gender_ = std::move(gender); }
    void setPhone(std::string phone) { phone_ = std::move(phone); }
    void setEmail(std::string email) { email_ = std::move(email); }

    virtual Role role() const = 0;

protected:
    std::string id_;
    std::string name_;
    std::string gender_;
    std::string phone_;
    std::string email_;
};

class Student : public Person {
public:
    Student() = default;
    Student(std::string id, std::string name, std::string gender, int grade,
            std::string classId, std::string phone, std::string email);

    int grade() const noexcept { return grade_; }
    const std::string& classId() const noexcept { return classId_; }
    void setGrade(int grade) { grade_ = grade; }
    void setClassId(std::string classId) { classId_ = std::move(classId); }

    Role role() const override { return Role::Student; }

private:
    int grade_ = 0;
    std::string classId_;
};

class Teacher : public Person {
public:
    Teacher() = default;
    Teacher(std::string id, std::string name, std::string gender,
            std::string managedClassId, std::string phone, std::string email);

    const std::string& managedClassId() const noexcept { return managedClassId_; }
    void setManagedClassId(std::string classId) { managedClassId_ = std::move(classId); }

    Role role() const override { return Role::Teacher; }

private:
    std::string managedClassId_;
};

struct SchoolClass {
    std::string id;
    std::string name;
    int grade = 0;
    std::string headTeacherId;
};

struct Course {
    std::string id;
    std::string name;
    double credit = 0.0;
};

struct GradeRecord {
    std::string studentId;
    std::string courseId;
    double score = 0.0;
};

} // namespace sms
