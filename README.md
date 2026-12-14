# Group18 · 学生成绩管理系统（C++ 课程实践）

这是一个采用 C++17 编写的控制台版学生成绩管理系统脚手架。数据使用 `data/` 下的文本文件保存，不依赖数据库和第三方库。当前阶段完成了整体分层、数据持久化、登录、三类角色菜单和少量可运行的基础业务，详细需求与后续任务见 [docs/architecture.md](docs/architecture.md)。

## 当前实现

- 三类用户登录：学生、教师（班主任）、超级管理员；账号由管理员统一创建的设计已体现在数据模型中。
- 登录账号、学生、教师、班级、课程、成绩六类数据的文本读写；缺少数据时自动生成演示数据。
- 学生：查看个人档案、查看课程成绩/总分/平均分/绩点、查看本人登录记录、修改密码。
- 教师：查看本班学生、按学号或姓名检索、查看本班成绩、录入或修改成绩并校验 0-100、修改密码。
- 管理员：查看全部账号、查看数据概览、查看与清空操作日志、备份数据、修改密码。
- 操作日志：登录、退出、修改密码、成绩写入、备份等行为会追加到 `data/logs.txt`。

以下功能目前以菜单占位或 TODO 形式保留，供后续迭代继续实现：

- 学生：班级总分/平均分排名、单科排名、个人成绩报表导出。
- 教师：学生信息编辑、班级统计、排名与图表、班级数据导出。
- 管理员：账号新增/删除/禁用、密码重置、全量数据增删改查、批量 TXT 导入导出、可视化统计、备份恢复。
- 通用：更强的密码哈希、并发/事务式保存、完整日志检索与分角色日志查看。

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

## 运行方式

```text
student_manager [数据目录]
```

- 不写参数时使用当前目录下的 `data/`。
- `data/users.txt` 不存在时会自动生成一套演示数据。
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
├── src/                  对应实现
│   ├── Models.cpp
│   ├── PasswordHasher.cpp
│   ├── storage/DataStore.cpp
│   ├── service/          登录、日志、学生/教师/管理员服务、报表服务
│   ├── ui/ConsoleApp.cpp
│   └── main.cpp
├── tests/test_smoke.cpp  基础冒烟测试
├── data/                 演示数据（UTF-8 文本）
└── docs/architecture.md  架构、数据格式与权限说明
```

## 数据文件

`data/` 下每个核心表一个文本文件，字段用 `|` 分隔，首行 `#` 开头的是格式说明：

| 文件 | 字段 |
| --- | --- |
| `users.txt` | `id|passwordHash|name|role|enabled` |
| `students.txt` | `id|name|gender|grade|classId|phone|email` |
| `teachers.txt` | `id|name|gender|managedClassId|phone|email` |
| `classes.txt` | `id|name|grade|headTeacherId` |
| `courses.txt` | `id|name|credit` |
| `grades.txt` | `studentId|courseId|score` |
| `logs.txt` | `时间|账号|身份|操作|详情`（运行时生成） |

`role` 取值为 `student`、`teacher`、`admin`；`enabled` 为 `1` 或 `0`。当前密码使用固定盐的 FNV 哈希保存，仅为脚手架演示手段，正式交付前应替换为 bcrypt/argon2 等专用密码哈希算法。

## 后续分工建议

1. 学生端：排名、绩点规则、个人报表导出。
2. 教师端：学生信息编辑、班级统计、排名、导入导出。
3. 管理员端：账号增删禁用与密码重置、全量与批量数据操作、备份恢复。
4. 通用：可视化图表、强密码哈希、日志检索与权限化清空、测试补充。

具体到人、按周次的任务和验收标准见 [docs/team-plan.md](docs/team-plan.md)。

更完整的类关系、权限矩阵和 TODO 见 [docs/architecture.md](docs/architecture.md)。
