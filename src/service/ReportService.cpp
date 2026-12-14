#include "sms/service/ReportService.hpp"

#include "sms/service/LogService.hpp"
#include "sms/storage/DataStore.hpp"

#include <utility>

namespace sms {

ReportService::ReportService(DataStore& store, LogService& log, std::filesystem::path dataDir)
    : store_(store), log_(log), dataDir_(std::move(dataDir)) {}

bool ReportService::exportStudentReport(const std::string& /*studentId*/,
                                        const std::filesystem::path& /*outputPath*/,
                                        std::string& error) {
    error = "TODO：个人成绩报表导出将在后续迭代实现";
    return false;
}

bool ReportService::exportClassReport(const std::string& /*classId*/,
                                      const std::filesystem::path& /*outputPath*/,
                                      std::string& error) {
    error = "TODO：班级数据报表导出将在后续迭代实现";
    return false;
}

bool ReportService::importGrades(const std::filesystem::path& /*inputPath*/,
                                 std::string& error) {
    error = "TODO：批量导入成绩将在后续迭代实现";
    return false;
}

bool ReportService::backupData(const std::string& operatorId,
                               const std::filesystem::path& targetDir, std::string& error) {
    std::error_code ec;
    std::filesystem::create_directories(targetDir, ec);
    if (ec) {
        error = "无法创建备份目录：" + ec.message();
        return false;
    }
    if (std::filesystem::equivalent(dataDir_, targetDir, ec)) {
        error = "备份目录不能与数据目录相同";
        return false;
    }

    std::filesystem::directory_iterator iterator(dataDir_, ec);
    if (ec) {
        error = "读取数据目录失败：" + ec.message();
        return false;
    }
    for (const auto& entry : iterator) {
        if (!entry.is_regular_file()) continue;
        const auto target = targetDir / entry.path().filename();
        std::filesystem::copy_file(entry.path(), target,
                                   std::filesystem::copy_options::overwrite_existing, ec);
        if (ec) {
            error = "复制文件失败：" + entry.path().filename().string() + "：" + ec.message();
            return false;
        }
    }

    log_.log(operatorId, "admin", "备份数据", "备份到 " + targetDir.string());
    return true;
}

} // namespace sms
