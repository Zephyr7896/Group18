#pragma once

#include "sms/service/LogService.hpp"

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace sms {

class DataStore;

// 报表导出、批量导入导出、日志导出和备份恢复的统一入口。
class ReportService {
public:
    ReportService(DataStore& store, LogService& log, std::filesystem::path dataDir);

    bool exportStudentReport(const std::string& studentId,
                             const std::string& courseId,
                             const std::filesystem::path& outputDir,
                             const std::string& operatorId,
                             std::filesystem::path& writtenFile,
                             std::string& error);

    bool exportClassReports(const std::string& classId,
                            const std::filesystem::path& outputDir,
                            const std::string& operatorId,
                            std::vector<std::filesystem::path>& writtenFiles,
                            std::string& error);

    bool exportLogs(const std::filesystem::path& outputDir,
                    const LogFilter& filter,
                    const std::string& operatorId,
                    std::filesystem::path& writtenFile,
                    std::string& error);

    // 批量导入成绩，格式为 studentId|courseId|score；classFilter 为空表示不按班级限制。
    bool importGrades(const std::filesystem::path& inputPath,
                      const std::string& classFilter,
                      const std::string& operatorId,
                      std::size_t& importedCount,
                      std::string& error);

    bool backupData(const std::string& operatorId,
                    const std::filesystem::path& targetDir,
                    std::string& error);
    bool restoreData(const std::string& operatorId,
                     const std::filesystem::path& backupDir,
                     std::string& error);

private:
    DataStore& store_;
    LogService& log_;
    std::filesystem::path dataDir_;
};

} // namespace sms
