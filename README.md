# Group18 · 学生成绩管理系统（C++ 课程实践）

这是一个采用 C++17 编写的控制台版学生成绩管理系统。数据使用 `data/` 下的文本文件保存，不依赖数据库和第三方库。当前阶段完成了整体分层、数据持久化、登录与账号管理、三类角色菜单、成绩与统计排名、数据可视化、操作日志、批量导入导出、报表和备份恢复等功能。详细需求与后续任务见 [docs/architecture.md](docs/architecture.md)。

> 本仓库以模块化 CMake 版本为准；旧的单文件实现已从主分支移除。

## 当前实现

- 三类用户登录：学生、教师（班主任）、超级管理员；账号由管理员统一创建；连续 3 次密码错误后锁定，管理员可解锁或重置密码。
- 登录账号、学生、教师、班级、课程、成绩六类数据的文本读写；数据目录为空时自动生成演示数据。
- 启动时校验数据文件：字段数量、类型、范围、重复 id、成绩 0～100，以及学生/教师/班级/班主任/账号档案之间的引用关系。
- 学生：查看个人档案、课程成绩/总分/平均分/绩点、班级总分/平均分/单科排名、本人登录记录；按全部或单科导出个人成绩报表。
- 教师：查看本班学生、按学号或姓名检索、查看本班成绩、录入或修改成绩并校验 0-100；查看班级排名、统计与图表；导出班级四类报表；批量导入本班成绩。
- 管理员：查看全部账号，新增/删除/启用/禁用/重置密码/解锁账号，数据概览，查看/检索/导出/清空操作日志，备份与恢复数据，批量导入导出，排名/统计/图表，修改密码。
- 操作日志：登录、退出、修改密码、成绩写入、批量导入、报表导出、操作日志导出、备份和恢复等行为都会记录。
- 导出文件统一命名并按类别存放；登录失败锁定状态持久化到 `users.txt`。
- 排名口径：同一成绩同名次，同分按学号排序；未录入任何成绩的学生不参与总分/平均分排名，单科排名只包含已录入该科成绩的学生。

以下功能目前以菜单占位或 TODO 形式保留，供后续迭代继续实现：

- 教师：编辑本班学生信息。
- 管理员：学生、班级、课程、成绩的全量数据增删改查菜单。
- 通用：更强的密码哈希、并发/事务式保存、分角色日志查看。

## 构建

需要 CMake 3.16 或更高版本，以及支持 C++17 的编译器。程序使用 `std::filesystem`，建议使用 Visual Studio 2022、GCC 9+ 或 Apple Clang。

### Windows（Visual Studio 2022）

```powershell
cmake -S . -B build
cmake --build build --config Debug
.\build\Debug\student_manager.exe
```

### Linux / macOS

```bash
cmake -S . -B build
cmake --build build --parallel
./build/student_manager
```

运行测试：

```powershell
ctest --test-dir build -C Debug --output-on-failure
```

CTest 注册了 `sms_smoke`（基础冒烟）、`sms_data`（数据校验、日志、导入导出、报表、备份恢复）、`sms_user_auth`（用户与权限模块测试）和 `sms_grade_stats`（成绩与统计模块测试）四个测试。

## 运行方式

```text
student_manager [数据目录]
```

- 不写参数时使用当前目录下的 `data/`。
- 数据目录中没有任何核心数据文件（`users.txt`、`students.txt`、`teachers.txt`、`classes.txt`、`courses.txt`、`grades.txt`）时会自动生成一套演示数据；如果只缺 `users.txt` 但其他核心文件仍在，程序会报错并拒绝覆盖已有数据。
- 运行期间可以在登录处输入 `q` 退出；各角色菜单中输入 `0` 返回登录界面。
- 删除 `data/` 后重新启动可以恢复演示数据。

### 演示账号

| 角色 | 账号 | 密码 |
| --- | --- | --- |
| 超级管理员 | `admin` | `admin123` |
| 教师（计算机2601班） | `T001` | `teacher123` |
| 教师（计算机2602班） | `T002` | `teacher123` |
| 学生 | `S2026001` ~ `S2026005` | `student123` |

演示学生中，`S2026001`～`S2026004` 属于 `C01`，`S2026005` 属于 `C02`。

## 目录结构

```text
.
├── CMakeLists.txt
├── include/sms/          数据模型、存储、服务和界面接口
├── include/group18/     用户权限与成绩统计模块接口
├── src/                  对应实现
│   ├── Models.cpp
│   ├── PasswordHasher.cpp
│   ├── storage/DataStore.cpp
│   ├── service/          登录、日志、学生/教师/管理员服务、报表服务
│   ├── group18/          user_auth.cpp、grade_stats.cpp 模块实现
│   ├── ui/ConsoleApp.cpp
│   └── main.cpp
├── tests/test_smoke.cpp      基础冒烟测试
├── tests/test_data_report.cpp 数据、日志、导入导出和备份恢复测试
├── tests/test_user_auth.cpp  用户与权限模块测试
├── tests/test_grade_stats.cpp 成绩与统计模块测试
├── templates/grades_import.txt 批量导入成绩模板
├── data/                 演示数据（UTF-8 文本）
├── docs/architecture.md  架构、数据格式与权限说明
├── docs/team-plan.md     成员分工与周计划
├── docs/用户与权限_彭子轩.md
└── docs/成绩与统计-李昕颖.md
```

## 数据文件

`data/` 下每个核心表一个文本文件，字段用 `|` 分隔，首行 `#` 开头的是格式说明：

| 文件 | 字段 |
| --- | --- |
| `users.txt` | `id|passwordHash|name|role|enabled|failedAttempts|locked` |
| `students.txt` | `id|name|gender|grade|classId|phone|email` |
| `teachers.txt` | `id|name|gender|managedClassId|phone|email` |
| `classes.txt` | `id|name|grade|headTeacherId` |
| `courses.txt` | `id|name|credit` |
| `grades.txt` | `studentId|courseId|score` |
| `logs.txt` | `时间|账号|身份|操作|详情`（运行时生成） |
| `login_logs.txt` | `时间|账号|身份|操作|详情`（登录记录，运行时生成） |

`role` 取值为 `student`、`teacher`、`admin`；`enabled` 为 `1` 或 `0`；`failedAttempts` 为连续失败次数，`locked` 为锁定标志。连续 3 次密码错误后会锁定账号，管理员可在“账号管理”中解锁或重置密码。当前密码使用固定盐的 FNV 哈希保存，仅为脚手架演示手段，正式交付前应替换为 bcrypt/argon2 等专用密码哈希算法。旧版 5 列 `users.txt` 仍可读取，新保存统一写 7 列。

## 导出、导入与备份

导出文件统一命名为 `类型_范围_YYYYMMDD-HHMMSS.txt`，同一秒内重名时在扩展名前追加 `_2`、`_3`；分类目录为：

```text
<导出目录>/students/              学生成绩单
<导出目录>/classes/<班级编号>/     班级学生信息、班级成绩单、班级排名表、班级统计报表
<导出目录>/logs/                  操作日志
```

批量导入成绩使用 [templates/grades_import.txt](templates/grades_import.txt) 的格式：每行 `studentId|courseId|score`，空行和 `#` 开头的注释行忽略。导入会先校验整个文件，全部通过后才写入；成绩范围错误、学生或课程不存在、班级不匹配、重复记录都会指出文件中的行号，且不会改变现有数据。

操作日志和登录记录分开保存：管理员清空操作日志只会清空 `data/logs.txt`，`data/login_logs.txt` 中的登录历史仍保留。管理员菜单可以按账号、身份、操作和时间检索日志，也可以导出日志。

备份写入 `backup_manifest.txt`（`version=1`）和全部数据/日志文件。恢复前会校验清单版本、引用关系和成绩范围，恢复失败时回滚当前文件。

## 后续分工建议

1. 教师端：编辑本班学生信息。
2. 管理员端：学生、班级、课程、成绩的全量数据增删改查菜单。
3. 通用：强密码哈希、并发/事务式保存和分角色日志查看。

具体到人、按周次的任务和验收标准见 [docs/team-plan.md](docs/team-plan.md)。

更完整的类关系、权限矩阵和 TODO 见 [docs/architecture.md](docs/architecture.md)。
