#pragma once

#include <filesystem>
#include <string>

namespace sms {

class DataStore;
class LogService;

// 导入导出、备份和后续统计图表的统一入口。脚手架先实现备份，其余留作后续任务。
class ReportService {
public:
    ReportService(DataStore& store, LogService& log, std::filesystem::path dataDir);

    bool exportStudentReport(const std::string& studentId,
                             const std::filesystem::path& outputPath, std::string& error);
    bool exportClassReport(const std::string& classId,
                           const std::filesystem::path& outputPath, std::string& error);
    bool importGrades(const std::filesystem::path& inputPath, std::string& error);
    bool backupData(const std::string& operatorId,
                    const std::filesystem::path& targetDir, std::string& error);

private:
    DataStore& store_;
    LogService& log_;
    std::filesystem::path dataDir_;
};

} // namespace sms
