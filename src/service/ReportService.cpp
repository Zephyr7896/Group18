/*
 * ReportService.cpp —— 报表导出、批量导入成绩、日志导出、备份/恢复实现
 *
 * 代码结构：
 *   1. 文件读写、路径清理、时间格式化、权限辅助；
 *   2. 报表内容生成（学生信息、成绩单、排名表、统计表）；
 *   3. 备份清单解析和当前文件快照/回滚；
 *   4. 对外服务方法（export / import / backup / restore）。
 *
 * 原则：
 *   - 导出/导入/备份/恢复都要再次校验 operatorId 的账号状态与角色；
 *   - 导出文件统一由 makeUniqueExportPath() 命名；
 *   - 批量导入先把整份文件校验完，全部通过后才写 DataStore；
 *   - 恢复前先完整校验备份，并保存当前文件，失败时回滚。
 */

#include "sms/service/ReportService.hpp"

#include "sms/service/AuthService.hpp"
#include "sms/service/StudentService.hpp"
#include "sms/storage/DataStore.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <map>
#include <set>
#include <sstream>
#include <utility>
#include <vector>

namespace sms {
namespace {

// 文件级常量：backup_manifest.txt 是备份目录的版本和文件清单。
constexpr const char* backupManifestName = "backup_manifest.txt";

// 六张核心表的文件名（与 DataStore 的读写约定保持一致）。
const std::vector<std::string>& coreDataFiles() {
    static const std::vector<std::string> files = {
        "users.txt", "students.txt", "teachers.txt", "classes.txt", "courses.txt", "grades.txt",
    };
    return files;
}

// 恢复备份时至少必须存在的文件：六张核心表 + 操作日志。
const std::vector<std::string>& requiredBackupFiles() {
    static const std::vector<std::string> files = {
        "users.txt", "students.txt", "teachers.txt", "classes.txt", "courses.txt", "grades.txt",
        "logs.txt",
    };
    return files;
}

// 去掉字段两端的空白；文本/导入文件的行尾可能带空格或 CRLF。
std::string trim(const std::string& text) {
    std::size_t begin = 0;
    while (begin < text.size() && std::isspace(static_cast<unsigned char>(text[begin]))) ++begin;
    std::size_t end = text.size();
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1]))) --end;
    return text.substr(begin, end - begin);
}

// 按分隔符切分一行，并对每一列做 trim；用于 CSV/TXT 导入和清单解析。
std::vector<std::string> split(const std::string& line, char delimiter) {
    std::vector<std::string> fields;
    std::size_t start = 0;
    while (true) {
        const std::size_t pos = line.find(delimiter, start);
        if (pos == std::string::npos) {
            fields.push_back(trim(line.substr(start)));
            break;
        }
        fields.push_back(trim(line.substr(start, pos - start)));
        start = pos + 1;
    }
    return fields;
}

// std::filesystem::u8path 在 C++17 下把 UTF-8 字符串转换成路径；
// 这里的两个函数让导出文件名和错误信息都统一使用 UTF-8。
std::filesystem::path utf8Path(const std::string& text) {
    return std::filesystem::u8path(text);
}

// 把路径转换回 UTF-8 字符串，用于日志和错误提示。
std::string pathToUtf8(const std::filesystem::path& path) {
    return path.u8string();
}

// 报表中数字统一保留 1 位小数。
std::string formatNumber(double value) {
    std::ostringstream out;
    out << std::fixed << std::setprecision(1) << value;
    return out.str();
}

// 用当前本地时间格式化字符串；格式由调用方指定。
std::string formatNow(const char* format) {
    const std::time_t time = std::time(nullptr);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &time);
#else
    localtime_r(&time, &local);
#endif
    std::ostringstream out;
    out << std::put_time(&local, format);
    return out.str();
}

// 报表内的“生成时间”，格式为 YYYY-MM-DD HH:MM:SS。
std::string currentTimestamp() {
    return formatNow("%Y-%m-%d %H:%M:%S");
}

// C2 统一命名使用的时间戳，格式为 YYYYMMDD-HHMMSS。
std::string fileTimestamp() {
    return formatNow("%Y%m%d-%H%M%S");
}

/*
 * 清理文件名中的非法字符：路径分隔符、Windows 保留字符和控制字符都替换成下划线；
 * 空字符串、"."、".." 也替换成 "_"，避免生成非法路径。
 */
std::string sanitizeComponent(const std::string& text) {
    std::string result;
    result.reserve(text.size());
    for (const unsigned char ch : text) {
        if (ch < 0x20 || ch == '/' || ch == '\\' || ch == ':' || ch == '*' || ch == '?'
            || ch == '"' || ch == '<' || ch == '>' || ch == '|') {
            result.push_back('_');
        } else {
            result.push_back(static_cast<char>(ch));
        }
    }
    if (result.empty() || result == "." || result == "..") return "_";
    return result;
}

// 根据账号 id 获取角色编码，用于写入日志；账号不存在时返回 unknown。
std::string roleOf(const DataStore& store, const std::string& operatorId) {
    const User* user = store.findUser(operatorId);
    return user ? roleToString(user->role()) : "unknown";
}

// 服务层权限检查的基础：账号必须存在、启用且未锁定。
const User* activeUser(const DataStore& store, const std::string& operatorId) {
    const User* user = store.findUser(operatorId);
    if (!user || !user->enabled() || user->locked()) return nullptr;
    return user;
}

// 以二进制方式写入整个字符串；成功返回 true，失败把原因写入 error。
bool writeTextFile(const std::filesystem::path& path, const std::string& content, std::string& error) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        error = "无法写入文件：" + pathToUtf8(path);
        return false;
    }
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    if (!out) {
        error = "写入文件失败：" + pathToUtf8(path);
        return false;
    }
    return true;
}

// 读取整个文件到字符串；返回 false 时 error 中说明是打开失败还是读取失败。
bool readBinaryFile(const std::filesystem::path& path, std::string& content, std::string& error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        error = "无法读取文件：" + pathToUtf8(path);
        return false;
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();
    if (in.bad()) {
        error = "读取文件失败：" + pathToUtf8(path);
        return false;
    }
    content = buffer.str();
    return true;
}

// 以二进制方式覆盖写入文件；备份恢复时用它复制清单中的每个文件。
bool writeBinaryFile(const std::filesystem::path& path, const std::string& content, std::string& error) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        error = "无法写入文件：" + pathToUtf8(path);
        return false;
    }
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    if (!out) {
        error = "写入文件失败：" + pathToUtf8(path);
        return false;
    }
    return true;
}

// 严格解析成绩：必须整串都是数字、有限值，并且落在 0～100。
bool parseScore(const std::string& text, double& score) {
    try {
        std::size_t consumed = 0;
        score = std::stod(text, &consumed);
        return consumed == text.size() && std::isfinite(score) && score >= 0.0 && score <= 100.0;
    } catch (const std::exception&) {
        return false;
    }
}

/*
 * C2 导出统一命名：
 *   <directory>/<type>_<scope>_<timestamp>.txt
 * 同一秒内已存在同名文件时，在扩展名前追加 _2、_3。
 * 目录不存在会自动创建；失败时返回空路径并通过 error 返回原因。
 */
std::filesystem::path makeUniqueExportPath(const std::filesystem::path& directory,
                                           const std::string& type,
                                           const std::string& scope,
                                           const std::string& timestamp,
                                           std::string& error) {
    std::error_code ec;
    std::filesystem::create_directories(directory, ec);
    if (ec) {
        error = "无法创建导出目录 " + pathToUtf8(directory) + "：" + ec.message();
        return {};
    }

    const std::string base = type + "_" + sanitizeComponent(scope) + "_" + timestamp;
    std::filesystem::path candidate = directory / utf8Path(base + ".txt");
    int suffix = 2;
    while (true) {
        ec.clear();
        const bool exists = std::filesystem::exists(candidate, ec);
        if (ec) {
            error = "检查导出文件失败：" + ec.message();
            return {};
        }
        if (!exists) return candidate;
        candidate = directory / utf8Path(base + "_" + std::to_string(suffix++) + ".txt");
    }
}

// 取某个班级的全部学生（只返回指针，不复制 Student）。
std::vector<const Student*> classStudents(const DataStore& store, const std::string& classId) {
    std::vector<const Student*> students;
    for (const auto& [id, student] : store.students()) {
        if (student.classId() == classId) students.push_back(&student);
    }
    return students;
}

// 取全部课程，按 DataStore 中的 map 顺序（课程 id 升序）返回。
std::vector<const Course*> allCourses(const DataStore& store) {
    std::vector<const Course*> courses;
    for (const auto& [id, course] : store.courses()) courses.push_back(&course);
    return courses;
}

// 一条班级统计用的数据：学生指针、已录入成绩的课程分数、总分、平均分。
struct StudentStat {
    const Student* student = nullptr;
    double total = 0.0;
    double average = 0.0;
    std::map<std::string, double> scores;
};

/*
 * 为班级报表预处理每个学生的成绩。
 * 没有成绩的学生也会保留一条 StudentStat（scores 为空、total/average 为 0），
 * 这样成绩单仍能显示“未录入”，而排名时会单独排除。
 */
std::vector<StudentStat> buildStats(const DataStore& store, const std::string& classId,
                                    const std::vector<const Course*>& courses) {
    std::vector<StudentStat> stats;
    for (const Student* student : classStudents(store, classId)) {
        StudentStat stat;
        stat.student = student;
        for (const Course* course : courses) {
            if (const GradeRecord* grade = store.findGrade(student->id(), course->id)) {
                stat.scores[course->id] = grade->score;
                stat.total += grade->score;
            }
        }
        if (!stat.scores.empty()) {
            stat.average = stat.total / static_cast<double>(stat.scores.size());
        }
        stats.push_back(std::move(stat));
    }
    return stats;
}

// 同分判断使用很小的容差，避免浮点累加误差导致同分被分成不同名次。
bool sameScore(double left, double right) {
    return std::fabs(left - right) < 1e-9;
}

/*
 * 计算并列名次：
 *   - 按成绩降序排列；同分按学号升序排列；
 *   - 同分同名次（例如 90、90、85 得到 1、1、3）；
 *   - 返回“学号 -> 名次”的 map。
 */
std::map<std::string, int> rankStudents(const std::vector<std::pair<std::string, double>>& values) {
    std::vector<std::pair<std::string, double>> sorted = values;
    std::sort(sorted.begin(), sorted.end(), [](const auto& left, const auto& right) {
        if (!sameScore(left.second, right.second)) return left.second > right.second;
        return left.first < right.first;
    });
    std::map<std::string, int> ranks;
    int rank = 0;
    double previous = 0.0;
    bool hasPrevious = false;
    for (std::size_t i = 0; i < sorted.size(); ++i) {
        if (!hasPrevious || !sameScore(sorted[i].second, previous)) {
            rank = static_cast<int>(i + 1);
            previous = sorted[i].second;
            hasPrevious = true;
        }
        ranks[sorted[i].first] = rank;
    }
    return ranks;
}

// 生成“班级学生信息”报表：班级信息、班主任和本班学生列表。
std::string buildStudentInfoReport(const SchoolClass& item, const Teacher* headTeacher,
                                   const std::vector<const Student*>& students) {
    std::ostringstream out;
    out << "# 班级学生信息\n";
    out << "生成时间：" << currentTimestamp() << "\n";
    out << "班级：" << item.id << "（" << item.name << "）\n";
    out << "年级：" << item.grade << "\n";
    out << "班主任：" << item.headTeacherId;
    if (headTeacher) out << "（" << headTeacher->name() << "）";
    out << "\n";
    out << "学生人数：" << students.size() << "\n\n";
    out << "学号 | 姓名 | 性别 | 年级 | 班级编号 | 班级名称 | 手机 | 邮箱\n";
    for (const Student* student : students) {
        out << student->id() << " | " << student->name() << " | " << student->gender() << " | "
            << student->grade() << " | " << student->classId() << " | " << item.name << " | "
            << student->phone() << " | " << student->email() << "\n";
    }
    return out.str();
}

/*
 * 生成“班级全科成绩单”。
 * 每个学生一行，未录入的课程显示“未录入”；总分/平均分只统计已录入的课程。
 */
std::string buildGradeSheetReport(const SchoolClass& item,
                                  const std::vector<const Course*>& courses,
                                  const std::vector<StudentStat>& stats) {
    std::ostringstream out;
    out << "# 班级全科成绩单\n";
    out << "生成时间：" << currentTimestamp() << "\n";
    out << "班级：" << item.id << "（" << item.name << "）\n";
    out << "说明：未录入课程不计入总分和平均分。\n\n";
    out << "学号 | 姓名";
    for (const Course* course : courses) out << " | " << course->id << " " << course->name;
    out << " | 总分 | 平均分\n";
    for (const auto& stat : stats) {
        out << stat.student->id() << " | " << stat.student->name();
        for (const Course* course : courses) {
            const auto found = stat.scores.find(course->id);
            out << " | ";
            if (found == stat.scores.end()) out << "未录入";
            else out << formatNumber(found->second);
        }
        out << " | " << formatNumber(stat.total) << " | " << formatNumber(stat.average) << "\n";
    }
    return out.str();
}

/*
 * 生成“班级排名表”。
 *
 * 统计口径：
 *   - 总分/平均分排名只包含至少有一门成绩的学生；
 *   - 单科排名只包含该科有成绩的学生；
 *   - 同分同名次，同分按学号排序；
 *   - 同时输出总分名次和平均分名次，单科分别输出名次。
 */
std::string buildRankingReport(const SchoolClass& item,
                               const std::vector<const Course*>& courses,
                               const std::vector<StudentStat>& stats) {
    std::ostringstream out;
    out << "# 班级排名表\n";
    out << "生成时间：" << currentTimestamp() << "\n";
    out << "班级：" << item.id << "（" << item.name << "）\n";
    out << "说明：同分同名次，未录入课程不计入总分和平均分；未录入任何成绩的学生不参与总分/平均分排名。\n\n";

    std::map<std::string, std::string> names;
    std::vector<std::pair<std::string, double>> totalValues;
    std::vector<std::pair<std::string, double>> averageValues;
    std::vector<StudentStat> ranked;
    for (const auto& stat : stats) {
        names[stat.student->id()] = stat.student->name();
        // 没有成绩的学生不进入总分/平均分排名。
        if (stat.scores.empty()) continue;
        totalValues.emplace_back(stat.student->id(), stat.total);
        averageValues.emplace_back(stat.student->id(), stat.average);
        ranked.push_back(stat);
    }
    const auto totalRanks = rankStudents(totalValues);
    const auto averageRanks = rankStudents(averageValues);

    std::vector<StudentStat> sorted = ranked;
    std::sort(sorted.begin(), sorted.end(), [](const StudentStat& left, const StudentStat& right) {
        if (!sameScore(left.total, right.total)) return left.total > right.total;
        if (!sameScore(left.average, right.average)) return left.average > right.average;
        return left.student->id() < right.student->id();
    });

    out << "## 总分/平均分排名\n";
    if (sorted.empty()) {
        out << "暂无已录入成绩的学生，无法生成总分/平均分排名。\n";
    } else {
        out << "总分名次 | 平均分名次 | 学号 | 姓名 | 总分 | 平均分\n";
        for (const auto& stat : sorted) {
            out << totalRanks.at(stat.student->id()) << " | " << averageRanks.at(stat.student->id())
                << " | " << stat.student->id() << " | " << stat.student->name() << " | "
                << formatNumber(stat.total) << " | " << formatNumber(stat.average) << "\n";
        }
    }

    out << "\n## 单科排名\n";
    for (const Course* course : courses) {
        out << "### " << course->id << " " << course->name << "\n";
        std::vector<std::pair<std::string, double>> values;
        for (const auto& stat : stats) {
            const auto found = stat.scores.find(course->id);
            // 只把该科有成绩的学生放入单科排名。
            if (found != stat.scores.end()) values.emplace_back(stat.student->id(), found->second);
        }
        if (values.empty()) {
            out << "暂无成绩。\n\n";
            continue;
        }
        const auto ranks = rankStudents(values);
        std::sort(values.begin(), values.end(), [](const auto& left, const auto& right) {
            if (!sameScore(left.second, right.second)) return left.second > right.second;
            return left.first < right.first;
        });
        out << "名次 | 学号 | 姓名 | 成绩\n";
        for (const auto& [studentId, score] : values) {
            out << ranks.at(studentId) << " | " << studentId << " | " << names.at(studentId)
                << " | " << formatNumber(score) << "\n";
        }
        out << "\n";
    }
    return out.str();
}

// 生成“班级统计报表”：每门课程的平均分、最高/最低分、及格/不及格人数和及格率。
std::string buildStatsReport(const SchoolClass& item,
                             const std::vector<const Course*>& courses,
                             const std::vector<StudentStat>& stats) {
    std::ostringstream out;
    out << "# 班级统计报表\n";
    out << "生成时间：" << currentTimestamp() << "\n";
    out << "班级：" << item.id << "（" << item.name << "）\n";
    out << "班级人数：" << stats.size() << "\n";
    out << "说明：及格线为 60 分，无成绩的课程统计显示为“-”。\n\n";
    out << "课程编号 | 课程名称 | 有成绩人数 | 平均分 | 最高分 | 最低分 | 及格人数 | 不及格人数 | 及格率\n";
    for (const Course* course : courses) {
        int count = 0;
        int pass = 0;
        int fail = 0;
        double sum = 0.0;
        double maxScore = 0.0;
        double minScore = 0.0;
        bool hasScore = false;
        for (const auto& stat : stats) {
            const auto found = stat.scores.find(course->id);
            if (found == stat.scores.end()) continue;
            const double score = found->second;
            ++count;
            sum += score;
            if (!hasScore) {
                maxScore = minScore = score;
                hasScore = true;
            } else {
                maxScore = std::max(maxScore, score);
                minScore = std::min(minScore, score);
            }
            if (score >= 60.0) ++pass;
            else ++fail;
        }
        out << course->id << " | " << course->name << " | " << count << " | ";
        if (count > 0) {
            out << formatNumber(sum / static_cast<double>(count)) << " | "
                << formatNumber(maxScore) << " | " << formatNumber(minScore) << " | "
                << pass << " | " << fail << " | "
                << formatNumber(100.0 * static_cast<double>(pass) / static_cast<double>(count)) << "%";
        } else {
            out << "- | - | - | 0 | 0 | -";
        }
        out << "\n";
    }
    return out.str();
}

// 把多个导出文件路径用中文分号连接，写入日志详情。
std::string joinPaths(const std::vector<std::filesystem::path>& paths) {
    std::ostringstream out;
    for (std::size_t i = 0; i < paths.size(); ++i) {
        if (i > 0) out << "；";
        out << pathToUtf8(paths[i]);
    }
    return out.str();
}

// 备份清单的解析结果：版本、创建时间和文件列表。
struct BackupManifest {
    std::string version;
    std::string created;
    std::vector<std::string> files;
};

// 备份清单中的文件名必须是纯文件名，不能带路径分隔符，避免恢复时越出备份目录。
bool isPlainFileName(const std::string& name) {
    if (name.empty() || name == "." || name == "..") return false;
    return name.find_first_of("/\\") == std::string::npos;
}

/*
 * 读取 backup_manifest.txt：
 *   version=1           清单版本，目前只接受 1；
 *   created=...         备份时间；
 *   file=<name>         备份文件列表，一项一行。
 * 缺少版本号、版本不支持、文件列表为空或缺少清单文件都会返回失败。
 */
bool readBackupManifest(const std::filesystem::path& backupDir, BackupManifest& manifest,
                        std::string& error) {
    std::ifstream in(backupDir / backupManifestName);
    if (!in) {
        error = "备份目录缺少 " + std::string(backupManifestName);
        return false;
    }
    manifest = BackupManifest{};
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        if (line.rfind("version=", 0) == 0) {
            manifest.version = line.substr(8);
        } else if (line.rfind("created=", 0) == 0) {
            manifest.created = line.substr(8);
        } else if (line.rfind("file=", 0) == 0) {
            manifest.files.push_back(line.substr(5));
        }
    }
    if (manifest.version.empty()) {
        error = "备份清单缺少版本号";
        return false;
    }
    if (manifest.version != "1") {
        error = "不支持的备份版本：" + manifest.version;
        return false;
    }
    if (manifest.files.empty()) {
        error = "备份清单没有文件列表";
        return false;
    }
    return true;
}

// 恢复前的内存快照：记录文件原来是否存在以及原内容。
struct SavedFile {
    bool existed = false;
    std::string content;
};

/*
 * 回滚辅助：把快照中的文件写回数据目录。
 * 原来存在的文件恢复内容；原来不存在的文件则删除。
 * 该函数只在 restoreData() 失败时调用。
 */
bool restoreCurrentFiles(const std::filesystem::path& dataDir,
                         const std::map<std::string, SavedFile>& saved, std::string& error) {
    for (const auto& [name, file] : saved) {
        const std::filesystem::path target = dataDir / utf8Path(name);
        if (file.existed) {
            if (!writeBinaryFile(target, file.content, error)) return false;
        } else {
            std::error_code ec;
            std::filesystem::remove(target, ec);
        }
    }
    return true;
}

} // namespace

// 注入数据仓库、日志服务和当前数据目录。
ReportService::ReportService(DataStore& store, LogService& log, std::filesystem::path dataDir)
    : store_(store), log_(log), dataDir_(std::move(dataDir)) {}

/*
 * 导出学生个人成绩单。
 * 先做权限和课程校验，再汇总成绩、生成文本、写文件并记录“导出学生成绩单”日志。
 * courseId 为空导出全部课程；否则只保留该课程明细，汇总仍按全部已录入课程计算。
 */
bool ReportService::exportStudentReport(const std::string& studentId, const std::string& courseId,
                                        const std::filesystem::path& outputDir,
                                        const std::string& operatorId,
                                        std::filesystem::path& writtenFile, std::string& error) {
    const Student* student = store_.findStudent(studentId);
    if (!student) {
        error = "学生不存在：" + studentId;
        return false;
    }
    const User* actor = activeUser(store_, operatorId);
    if (!actor) {
        error = "操作者无效或无权导出学生成绩单";
        return false;
    }
    // 角色权限：管理员任意；学生本人；教师只限自己管理的班级。
    bool allowed = actor->role() == Role::Admin;
    if (actor->role() == Role::Student) {
        allowed = operatorId == studentId;
    } else if (actor->role() == Role::Teacher) {
        const Teacher* teacher = store_.findTeacher(operatorId);
        allowed = teacher && teacher->managedClassId() == student->classId();
    }
    if (!allowed) {
        error = "无权限导出该学生成绩单";
        return false;
    }
    const Course* filterCourse = nullptr;
    if (!courseId.empty()) {
        filterCourse = store_.findCourse(courseId);
        if (!filterCourse) {
            error = "课程不存在：" + courseId;
            return false;
        }
    }

    AuthService auth(store_, log_);
    StudentService studentService(store_, auth);
    // 先取全量汇总；如果指定了课程，只过滤明细，总分/平均分/绩点仍按全量计算。
    const GradeSummary summary = studentService.grades(studentId);

    std::vector<GradeLine> lines;
    if (filterCourse) {
        for (const auto& line : summary.lines) {
            if (line.courseId == courseId) lines.push_back(line);
        }
        if (lines.empty()) {
            error = "该学生没有课程 " + courseId + " 的成绩";
            return false;
        }
    } else {
        lines = summary.lines;
    }

    const SchoolClass* schoolClass = store_.findClass(student->classId());
    // 目录分类和 C2 命名：students/学生成绩单_学号_范围_时间.txt。
    const std::filesystem::path directory = outputDir / utf8Path("students");
    const std::string scope = sanitizeComponent(studentId) + "_"
                              + (courseId.empty() ? std::string("全部") : sanitizeComponent(courseId));
    const std::filesystem::path file = makeUniqueExportPath(directory, "学生成绩单", scope,
                                                            fileTimestamp(), error);
    if (file.empty()) return false;

    std::ostringstream out;
    out << "# 学生成绩单\n";
    out << "生成时间：" << currentTimestamp() << "\n";
    out << "学号：" << student->id() << "\n";
    out << "姓名：" << student->name() << "\n";
    out << "性别：" << student->gender() << "\n";
    out << "年级：" << student->grade() << "\n";
    out << "班级：" << student->classId();
    if (schoolClass) out << "（" << schoolClass->name << "）";
    out << "\n";
    out << "成绩范围：";
    if (filterCourse) out << "课程 " << filterCourse->id << " " << filterCourse->name;
    else out << "全部";
    out << "\n\n## 成绩明细\n";
    if (lines.empty()) {
        out << "暂无成绩记录。\n";
    } else {
        out << "课程编号 | 课程名称 | 学分 | 成绩\n";
        for (const auto& line : lines) {
            out << line.courseId << " | " << line.courseName << " | " << formatNumber(line.credit)
                << " | " << formatNumber(line.score) << "\n";
        }
    }
    out << "\n## 汇总（全部已录入课程）\n";
    out << "总分：" << formatNumber(summary.total) << "\n";
    out << "平均分：" << formatNumber(summary.average) << "\n";
    out << "绩点：" << formatNumber(summary.gpa) << "\n";

    if (!writeTextFile(file, out.str(), error)) return false;
    writtenFile = file;
    // 只有成功写入后才记录日志，并把实际导出范围写入详情。
    log_.log(operatorId, roleOf(store_, operatorId), "导出学生成绩单",
             "学生 " + studentId + "，范围 " + (courseId.empty() ? "全部" : courseId)
                 + "，文件 " + pathToUtf8(file));
    return true;
}

/*
 * 导出班级四类报表。
 * 四类内容先在内存中生成，再逐个写入同一个 classes/<班级>/ 目录；
 * 任意文件写入失败都会删除本次已经写出的文件，避免留下不完整的一套报表。
 */
bool ReportService::exportClassReports(const std::string& classId,
                                       const std::filesystem::path& outputDir,
                                       const std::string& operatorId,
                                       std::vector<std::filesystem::path>& writtenFiles,
                                       std::string& error) {
    writtenFiles.clear();
    const SchoolClass* item = store_.findClass(classId);
    if (!item) {
        error = "班级不存在：" + classId;
        return false;
    }
    const User* actor = activeUser(store_, operatorId);
    if (!actor) {
        error = "操作者无效或无权导出班级数据";
        return false;
    }
    bool allowed = actor->role() == Role::Admin;
    if (actor->role() == Role::Teacher) {
        const Teacher* teacher = store_.findTeacher(operatorId);
        allowed = teacher && teacher->managedClassId() == classId;
    } else if (actor->role() == Role::Student) {
        allowed = false;
    }
    if (!allowed) {
        error = "无权限导出该班级数据";
        return false;
    }
    const Teacher* headTeacher = store_.findTeacher(item->headTeacherId);
    // 先准备班级学生、全部课程和按学生汇总的成绩，四份报表共享同一份数据。
    const std::vector<const Student*> students = classStudents(store_, classId);
    const std::vector<const Course*> courses = allCourses(store_);
    const std::vector<StudentStat> stats = buildStats(store_, classId, courses);

    const std::filesystem::path directory = outputDir / utf8Path("classes")
                                            / utf8Path(sanitizeComponent(classId));
    const std::string stamp = fileTimestamp();
    const std::vector<std::pair<std::string, std::string>> contents = {
        {"班级学生信息", buildStudentInfoReport(*item, headTeacher, students)},
        {"班级成绩单", buildGradeSheetReport(*item, courses, stats)},
        {"班级排名表", buildRankingReport(*item, courses, stats)},
        {"班级统计报表", buildStatsReport(*item, courses, stats)},
    };

    // 只清理本次已经成功写出的文件，不删目录中其它已有报表。
    auto cleanup = [&writtenFiles]() {
        std::error_code ec;
        for (const auto& path : writtenFiles) std::filesystem::remove(path, ec);
        writtenFiles.clear();
    };

    for (const auto& [type, content] : contents) {
        const std::filesystem::path file = makeUniqueExportPath(directory, type, classId, stamp, error);
        if (file.empty()) {
            cleanup();
            return false;
        }
        if (!writeTextFile(file, content, error)) {
            cleanup();
            return false;
        }
        writtenFiles.push_back(file);
    }

    log_.log(operatorId, roleOf(store_, operatorId), "导出班级数据",
             "班级 " + classId + "，文件 " + joinPaths(writtenFiles));
    return true;
}

/*
 * 导出操作日志。
 * 仅管理员可调用；LogService::search 返回新记录在前，这里反转成时间正序后写文件。
 */
bool ReportService::exportLogs(const std::filesystem::path& outputDir, const LogFilter& filter,
                               const std::string& operatorId,
                               std::filesystem::path& writtenFile, std::string& error) {
    const User* actor = activeUser(store_, operatorId);
    if (!actor || actor->role() != Role::Admin) {
        error = "只有管理员可以导出操作日志";
        return false;
    }
    std::vector<LogEntry> entries = log_.search(filter);
    // 日志文件按时间正序导出，便于从头阅读；筛选条件仍由 filter 决定。
    std::reverse(entries.begin(), entries.end());

    const bool filtered = !filter.userId.empty() || !filter.role.empty() || !filter.action.empty()
                          || !filter.startTime.empty() || !filter.endTime.empty();
    const std::string scope = filter.userId.empty() ? (filtered ? "筛选" : "全部") : filter.userId;
    const std::filesystem::path directory = outputDir / utf8Path("logs");
    const std::filesystem::path file = makeUniqueExportPath(directory, "操作日志", scope,
                                                            fileTimestamp(), error);
    if (file.empty()) return false;

    std::ostringstream out;
    out << "# 操作日志\n";
    out << "生成时间：" << currentTimestamp() << "\n";
    out << "筛选条件：账号=" << (filter.userId.empty() ? "不限" : filter.userId)
        << "，身份=" << (filter.role.empty() ? "不限" : filter.role)
        << "，操作=" << (filter.action.empty() ? "不限" : filter.action)
        << "，开始时间=" << (filter.startTime.empty() ? "不限" : filter.startTime)
        << "，结束时间=" << (filter.endTime.empty() ? "不限" : filter.endTime) << "\n\n";
    out << "时间 | 账号 | 身份 | 操作 | 详情\n";
    if (entries.empty()) {
        out << "暂无符合条件的日志记录。\n";
    } else {
        for (const auto& entry : entries) {
            out << entry.time << " | " << entry.userId << " | " << entry.role << " | "
                << entry.action << " | " << entry.detail << "\n";
        }
    }

    if (!writeTextFile(file, out.str(), error)) return false;
    writtenFile = file;
    log_.log(operatorId, roleOf(store_, operatorId), "导出操作日志", "文件 " + pathToUtf8(file));
    return true;
}

/*
 * 批量导入成绩。
 *
 * 采用“先校验整份文件、全部通过后再写入”的策略：
 *   - 忽略空行、# 注释行，并兼容 UTF-8 BOM 和可选表头 studentId|courseId|score；
 *   - 逐行校验字段数、学生、班级范围、课程、成绩范围和文件内重复；
 *   - 中途任何一行出错都会立即返回，不修改已有成绩；
 *   - 全部通过后先保存旧成绩快照，写入失败则恢复快照。
 */
bool ReportService::importGrades(const std::filesystem::path& inputPath,
                                 const std::string& classFilter,
                                 const std::string& operatorId,
                                 std::size_t& importedCount, std::string& error) {
    importedCount = 0;
    const User* actor = activeUser(store_, operatorId);
    if (!actor) {
        error = "操作者无效或无权批量导入成绩";
        return false;
    }
    // 教师导入时必须同时提供自己管理的班级；管理员可以留空（全部）或指定班级。
    if (actor->role() == Role::Teacher) {
        const Teacher* teacher = store_.findTeacher(operatorId);
        if (!teacher || classFilter.empty() || teacher->managedClassId() != classFilter) {
            error = "教师只能批量导入本班成绩";
            return false;
        }
    } else if (actor->role() != Role::Admin) {
        error = "无权限批量导入成绩";
        return false;
    }
    if (!classFilter.empty() && !store_.findClass(classFilter)) {
        error = "班级不存在：" + classFilter;
        return false;
    }

    std::ifstream in(inputPath);
    if (!in) {
        error = "无法读取导入文件：" + pathToUtf8(inputPath);
        return false;
    }

    struct Update {
        std::string studentId;
        std::string courseId;
        double score;
    };
    // 待写入清单；只有整个文件都校验通过后，才会把 updates 写入 DataStore。
    std::vector<Update> updates;
    std::set<std::pair<std::string, std::string>> seen;
    const std::string fileLabel = pathToUtf8(inputPath);

    std::string line;
    std::size_t lineNo = 0;
    bool firstDataLine = true;
    while (std::getline(in, line)) {
        ++lineNo;
        if (lineNo == 1 && line.size() >= 3
            && static_cast<unsigned char>(line[0]) == 0xEF
            && static_cast<unsigned char>(line[1]) == 0xBB
            && static_cast<unsigned char>(line[2]) == 0xBF) {
            line.erase(0, 3);
        }
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const std::string cleaned = trim(line);
        if (cleaned.empty() || cleaned[0] == '#') continue;
        const auto fields = split(cleaned, '|');
        // 允许第一行是模板表头；不是表头时按普通数据行继续校验。
        if (firstDataLine) {
            firstDataLine = false;
            if (fields.size() == 3 && fields[0] == "studentId" && fields[1] == "courseId"
                && fields[2] == "score") {
                continue;
            }
        }
        const std::string where = fileLabel + " 第 " + std::to_string(lineNo) + " 行：";
        if (fields.size() != 3) {
            error = where + "字段数量应为 3（studentId|courseId|score）";
            return false;
        }
        if (fields[0].empty() || fields[1].empty()) {
            error = where + "学号或课程编号为空";
            return false;
        }
        const Student* student = store_.findStudent(fields[0]);
        if (!student) {
            error = where + "学生不存在：" + fields[0];
            return false;
        }
        if (!classFilter.empty() && student->classId() != classFilter) {
            error = where + "学生 " + fields[0] + " 不属于班级 " + classFilter;
            return false;
        }
        if (!store_.findCourse(fields[1])) {
            error = where + "课程不存在：" + fields[1];
            return false;
        }
        double score = 0.0;
        if (!parseScore(fields[2], score)) {
            error = where + "成绩非法（应为 0～100 的数值）";
            return false;
        }
        const auto key = std::make_pair(fields[0], fields[1]);
        // 同一文件内重复的“学生+课程”直接拒绝，避免一条成绩被覆盖两次。
        if (!seen.insert(key).second) {
            error = where + "学生 " + fields[0] + " 的课程 " + fields[1] + " 在文件中重复";
            return false;
        }
        updates.push_back(Update{fields[0], fields[1], score});
    }

    if (updates.empty()) {
        error = "导入文件中没有可导入的成绩记录";
        return false;
    }

    // 写入前保存旧成绩；store_.save 失败时恢复，避免只改到内存/部分文件。
    const std::vector<GradeRecord> oldGrades = store_.grades();
    for (const auto& update : updates) {
        if (GradeRecord* grade = store_.findGrade(update.studentId, update.courseId)) {
            grade->score = update.score;
        } else {
            store_.grades().push_back(GradeRecord{update.studentId, update.courseId, update.score});
        }
    }

    std::string saveError;
    if (!store_.save(saveError)) {
        store_.grades() = oldGrades;
        error = "保存导入成绩失败：" + saveError;
        return false;
    }
    importedCount = updates.size();
    log_.log(operatorId, roleOf(store_, operatorId), "批量导入成绩",
             "文件 " + fileLabel + "，导入 " + std::to_string(importedCount) + " 条"
                 + (classFilter.empty() ? "" : "，班级 " + classFilter));
    return true;
}

/*
 * 备份当前 dataDir_ 到 targetDir。
 * 只允许管理员；备份前先校验当前数据。备份文件直接复制到目标目录，
 * 随后生成 backup_manifest.txt，restoreData() 依此判断版本和文件清单。
 */
bool ReportService::backupData(const std::string& operatorId,
                               const std::filesystem::path& targetDir, std::string& error) {
    const User* actor = activeUser(store_, operatorId);
    if (!actor || actor->role() != Role::Admin) {
        error = "只有管理员可以备份数据";
        return false;
    }
    std::string validationError;
    if (!store_.validate(validationError)) {
        error = "当前数据校验失败，不能备份：" + validationError;
        return false;
    }

    std::error_code ec;
    std::filesystem::create_directories(targetDir, ec);
    if (ec) {
        error = "无法创建备份目录 " + pathToUtf8(targetDir) + "：" + ec.message();
        return false;
    }
    const bool same = std::filesystem::equivalent(dataDir_, targetDir, ec);
    if (ec) {
        error = "无法比较数据目录和备份目录：" + ec.message();
        return false;
    }
    if (same) {
        error = "备份目录不能与数据目录相同";
        return false;
    }

    // 直接复制数据目录下的所有普通文件；跳过旧的备份清单和子目录。
    std::set<std::string> fileNames;
    std::filesystem::directory_iterator iterator(dataDir_, ec);
    if (ec) {
        error = "读取数据目录失败：" + ec.message();
        return false;
    }
    for (const auto& entry : iterator) {
        if (!entry.is_regular_file()) continue;
        const std::string name = entry.path().filename().u8string();
        if (name == backupManifestName) continue;
        std::filesystem::copy_file(entry.path(), targetDir / utf8Path(name),
                                   std::filesystem::copy_options::overwrite_existing, ec);
        if (ec) {
            error = "复制文件失败：" + name + "：" + ec.message();
            return false;
        }
        fileNames.insert(name);
    }

    if (!fileNames.count("logs.txt")) {
        // 即使当前没有操作日志，也生成一个空的 logs.txt，保证恢复必需文件齐全。
        if (!writeBinaryFile(targetDir / "logs.txt", std::string(), error)) return false;
        fileNames.insert("logs.txt");
    }

    // 清单只记录本次实际复制的文件；version 固定为 1。
    std::ostringstream manifest;
    manifest << "version=1\n";
    manifest << "created=" << currentTimestamp() << "\n";
    for (const auto& name : fileNames) manifest << "file=" << name << "\n";
    if (!writeTextFile(targetDir / backupManifestName, manifest.str(), error)) return false;

    log_.log(operatorId, roleOf(store_, operatorId), "备份数据",
             "备份到 " + pathToUtf8(targetDir));
    return true;
}

/*
 * 从 backupDir 恢复数据。
 *
 * 恢复流程：
 *   1. 管理员权限、目录存在性和目录不相同检查；
 *   2. 读取并校验备份清单、必需文件和各文件是否存在；
 *   3. 用临时 DataStore 加载备份，先完成 C3 数据校验；
 *   4. 把当前 dataDir_ 中对应的文件读入内存作为快照；
 *   5. 用备份内容覆盖文件，再重新 load() 验证；
 *   6. 任何一步失败都调用 rollback() 写回快照。
 */
bool ReportService::restoreData(const std::string& operatorId,
                                const std::filesystem::path& backupDir, std::string& error) {
    const User* actor = activeUser(store_, operatorId);
    if (!actor || actor->role() != Role::Admin) {
        error = "只有管理员可以恢复数据";
        return false;
    }
    std::error_code ec;
    if (!std::filesystem::is_directory(backupDir, ec)) {
        error = "备份目录不存在或不是目录：" + pathToUtf8(backupDir);
        return false;
    }

    const bool same = std::filesystem::equivalent(dataDir_, backupDir, ec);
    if (ec) {
        error = "无法比较数据目录和备份目录：" + ec.message();
        return false;
    }
    if (same) {
        error = "不能从当前数据目录本身恢复数据";
        return false;
    }

    // 清单和必需文件校验放在真正覆盖当前文件之前。
    BackupManifest manifest;
    if (!readBackupManifest(backupDir, manifest, error)) return false;
    for (const auto& name : manifest.files) {
        if (!isPlainFileName(name)) {
            error = "备份清单包含非法文件名：" + name;
            return false;
        }
    }
    for (const auto& required : requiredBackupFiles()) {
        if (std::find(manifest.files.begin(), manifest.files.end(), required) == manifest.files.end()) {
            error = "备份清单缺少必需文件：" + required;
            return false;
        }
    }
    for (const auto& name : manifest.files) {
        const std::filesystem::path source = backupDir / utf8Path(name);
        ec.clear();
        if (!std::filesystem::is_regular_file(source, ec) || ec) {
            error = "备份缺少文件或无法读取：" + name;
            return false;
        }
    }

    // 先构造临时 DataStore，只做加载和校验，不修改当前数据。
    DataStore backupStore(backupDir);
    std::string backupLoadError;
    if (!backupStore.load(backupLoadError)) {
        error = "备份数据校验失败：" + backupLoadError;
        return false;
    }

    // 保存清单中每个文件当前是否存在及其内容，供失败回滚使用。
    std::map<std::string, SavedFile> saved;
    for (const auto& name : manifest.files) {
        const std::filesystem::path current = dataDir_ / utf8Path(name);
        ec.clear();
        const bool exists = std::filesystem::exists(current, ec);
        if (ec) {
            error = "检查当前文件失败：" + name + "：" + ec.message();
            return false;
        }
        SavedFile file;
        file.existed = exists;
        if (exists && !readBinaryFile(current, file.content, error)) return false;
        saved[name] = std::move(file);
    }

    // rollback lambda：恢复当前文件快照，并尝试重新加载 DataStore。
    auto rollback = [&]() {
        std::string rollbackError;
        if (!restoreCurrentFiles(dataDir_, saved, rollbackError)) {
            error += "；回滚失败：" + rollbackError;
        }
        std::string reloadError;
        store_.load(reloadError);
        if (!reloadError.empty()) error += "；回滚后重新加载失败：" + reloadError;
    };

    // 逐个覆盖当前数据文件；任一文件读写失败都立即回滚。
    for (const auto& name : manifest.files) {
        std::string content;
        std::string fileError;
        if (!readBinaryFile(backupDir / utf8Path(name), content, fileError)) {
            error = "恢复文件失败：" + name + "：" + fileError;
            rollback();
            return false;
        }
        if (!writeBinaryFile(dataDir_ / utf8Path(name), content, fileError)) {
            error = "恢复文件失败：" + name + "：" + fileError;
            rollback();
            return false;
        }
    }

    // 文件复制完成后再走一次完整加载，检查引用关系和字段是否仍然有效。
    std::string loadError;
    if (!store_.load(loadError)) {
        error = "恢复后加载数据失败：" + loadError;
        rollback();
        return false;
    }

    // 恢复成功后才写“恢复数据”日志；此时内存中已经是恢复后的数据。
    log_.log(operatorId, roleOf(store_, operatorId), "恢复数据",
             "从 " + pathToUtf8(backupDir) + " 恢复");
    return true;
}

} // namespace sms
