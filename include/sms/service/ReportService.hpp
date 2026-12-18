#pragma once

#include "sms/service/LogService.hpp"

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace sms {

class DataStore;

/*
 * 报表与数据维护服务的接口。
 *
 * 负责四类操作：
 *   1. 学生个人成绩单、班级四类报表和操作日志导出；
 *   2. 批量导入成绩；
 *   3. 备份数据；
 *   4. 校验并恢复备份。
 *
 * 导出一律通过统一的命名函数写文件，目录约定为：
 *   <outputDir>/students/         学生成绩单
 *   <outputDir>/classes/<班级>/   班级学生信息、成绩单、排名表、统计报表
 *   <outputDir>/logs/             操作日志
 * 文件名格式为“类型_范围_YYYYMMDD-HHMMSS.txt”，重名时追加 _2、_3。
 *
 * 每个写操作都会根据 operatorId 再次检查当前登录账号及其权限，
 * 不能只依赖控制台菜单做权限隔离。
 */
class ReportService {
public:
    // store 用于读写业务数据，log 用于记录导出/导入/备份/恢复日志，
    // dataDir 是当前数据目录（恢复时需要与备份目录比较，并保存当前文件以便回滚）。
    ReportService(DataStore& store, LogService& log, std::filesystem::path dataDir);

    /*
     * 导出单个学生成绩单。
     * courseId 为空表示导出全部课程；指定课程时只筛选成绩明细，
     * 总分/平均分/绩点仍按该学生全部已录入课程计算。
     * 权限：管理员任意学生；教师只能导出本班学生；学生只能导出本人。
     * 成功时 writtenFile 为实际写入的文件路径。
     */
    bool exportStudentReport(const std::string& studentId,
                             const std::string& courseId,
                             const std::filesystem::path& outputDir,
                             const std::string& operatorId,
                             std::filesystem::path& writtenFile,
                             std::string& error);

    /*
     * 导出班级四类报表：班级学生信息、全科成绩单、排名表、统计报表。
     * 权限：管理员任意班级；教师只能导出本班；学生无权限。
     * 成功时 writtenFiles 保存四个文件路径；任一文件写入失败时
     * 会删除本次已经写出的文件，保证不留下半套报表。
     */
    bool exportClassReports(const std::string& classId,
                            const std::filesystem::path& outputDir,
                            const std::string& operatorId,
                            std::vector<std::filesystem::path>& writtenFiles,
                            std::string& error);

    /*
     * 导出操作日志。
     * 权限：仅管理员。filter 中空字段表示不筛选；
     * 导出文件按时间从旧到新排列，方便阅读和归档。
     * 成功时 writtenFile 为实际写入的文件路径。
     */
    bool exportLogs(const std::filesystem::path& outputDir,
                    const LogFilter& filter,
                    const std::string& operatorId,
                    std::filesystem::path& writtenFile,
                    std::string& error);

    /*
     * 批量导入成绩，文件格式为每行 studentId|courseId|score。
     * 权限：管理员可以导入任意班级；教师必须提供自己管理的 classFilter。
     * classFilter 为空表示不按班级过滤（仅管理员使用）。
     * 导入前会检查整份文件；任意一行不合法都不会修改现有成绩。
     * 成功时 importedCount 为导入条数；错误信息包含文件路径和行号。
     */
    bool importGrades(const std::filesystem::path& inputPath,
                      const std::string& classFilter,
                      const std::string& operatorId,
                      std::size_t& importedCount,
                      std::string& error);

    /*
     * 备份当前 dataDir_ 到 targetDir。
     * 权限：仅管理员。备份前先校验当前数据，且备份目录不能与数据目录相同。
     * 备份目录中会生成 backup_manifest.txt（version=1），列出本次备份的文件。
     */
    bool backupData(const std::string& operatorId,
                    const std::filesystem::path& targetDir,
                    std::string& error);

    /*
     * 从 backupDir 恢复数据。
     * 权限：仅管理员。恢复前先校验清单版本、文件名、必需文件，
     * 并用临时 DataStore 加载备份数据做完整性校验。
     * 恢复过程中会先保存当前文件；任一步失败都会尝试回滚当前数据。
     */
    bool restoreData(const std::string& operatorId,
                     const std::filesystem::path& backupDir,
                     std::string& error);

private:
    DataStore& store_;                    // 业务数据仓库
    LogService& log_;                     // 操作日志服务
    std::filesystem::path dataDir_;       // 当前数据目录
};

} // namespace sms
