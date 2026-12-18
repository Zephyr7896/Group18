#pragma once

#include "sms/Models.hpp"

#include <cstddef>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace sms {

// 基于文本文件的简单数据仓库。脚手架不使用数据库，所有数据保存在 data/ 下。
class DataStore {
public:
    explicit DataStore(std::filesystem::path dataDir);

    // 若数据目录没有任何核心数据文件则生成演示数据；若只缺 users.txt 但存在其他核心文件，
    // 返回错误且不覆盖已有数据。随后读取全部核心数据文件。
    bool loadOrCreate(std::string& error);
    // 只读取并校验已有数据，不自动生成演示数据。
    bool load(std::string& error);
    // 校验字段、范围和跨表引用关系；启动和保存时都会调用。
    bool validate(std::string& error) const;//合法性
    bool save(std::string& error) const;//把内存数据写回文本文件

    const std::filesystem::path& dataDir() const noexcept { return dataDir_; }
//成员变量，方便id查找
    std::map<std::string, User>& users() noexcept { return users_; }
    const std::map<std::string, User>& users() const noexcept { return users_; }
    std::map<std::string, Student>& students() noexcept { return students_; }
    const std::map<std::string, Student>& students() const noexcept { return students_; }
    std::map<std::string, Teacher>& teachers() noexcept { return teachers_; }
    const std::map<std::string, Teacher>& teachers() const noexcept { return teachers_; }
    std::map<std::string, SchoolClass>& classes() noexcept { return classes_; }
    const std::map<std::string, SchoolClass>& classes() const noexcept { return classes_; }
    std::map<std::string, Course>& courses() noexcept { return courses_; }
    const std::map<std::string, Course>& courses() const noexcept { return courses_; }
    std::vector<GradeRecord>& grades() noexcept { return grades_; }
    const std::vector<GradeRecord>& grades() const noexcept { return grades_; }
//find查找函数
    User* findUser(const std::string& id);
    const User* findUser(const std::string& id) const;
    Student* findStudent(const std::string& id);
    const Student* findStudent(const std::string& id) const;
    Teacher* findTeacher(const std::string& id);
    const Teacher* findTeacher(const std::string& id) const;
    SchoolClass* findClass(const std::string& id);
    const SchoolClass* findClass(const std::string& id) const;
    Course* findCourse(const std::string& id);
    const Course* findCourse(const std::string& id) const;
    GradeRecord* findGrade(const std::string& studentId, const std::string& courseId);
    const GradeRecord* findGrade(const std::string& studentId, const std::string& courseId) const;

private:
    void seedDemoData();
    bool loadUsers(std::string& error);
    bool loadStudents(std::string& error);
    bool loadTeachers(std::string& error);
    bool loadClasses(std::string& error);
    bool loadCourses(std::string& error);
    bool loadGrades(std::string& error);

    std::filesystem::path dataDir_;
    std::map<std::string, User> users_;
    std::map<std::string, Student> students_;
    std::map<std::string, Teacher> teachers_;
    std::map<std::string, SchoolClass> classes_;
    std::map<std::string, Course> courses_;
    std::vector<GradeRecord> grades_;

    // 最近一次加载时的行号，用于启动校验的错误定位。
    std::map<std::string, std::size_t> userLines_;
    std::map<std::string, std::size_t> studentLines_;
    std::map<std::string, std::size_t> teacherLines_;
    std::map<std::string, std::size_t> classLines_;
    std::map<std::string, std::size_t> courseLines_;
    std::vector<std::size_t> gradeLines_;
};

} // namespace sms
