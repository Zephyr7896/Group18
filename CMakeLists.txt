cmake_minimum_required(VERSION 3.16)

project(Group18 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/utf-8)
endif()

add_library(sms_core
    src/Models.cpp
    src/PasswordHasher.cpp
    src/storage/DataStore.cpp
    src/service/LogService.cpp
    src/service/AuthService.cpp
    src/service/StudentService.cpp
    src/service/TeacherService.cpp
    src/service/AdminService.cpp
    src/service/ReportService.cpp
    src/group18/grade_stats.cpp
)
target_include_directories(sms_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

add_library(sms_ui
    src/ui/ConsoleApp.cpp
)
target_link_libraries(sms_ui PUBLIC sms_core)

add_executable(student_manager
    src/main.cpp
)
target_link_libraries(student_manager PRIVATE sms_ui)

include(CTest)
if(BUILD_TESTING)
    add_executable(sms_smoke_test
        tests/test_smoke.cpp
    )
    target_link_libraries(sms_smoke_test PRIVATE sms_core)
    add_test(NAME sms_smoke COMMAND sms_smoke_test)

    add_executable(sms_data_test
        tests/test_data_report.cpp
    )
    target_link_libraries(sms_data_test PRIVATE sms_core)
    add_test(NAME sms_data COMMAND sms_data_test)

    add_executable(sms_user_auth_test
        tests/test_user_auth.cpp
        src/group18/user_auth.cpp
    )
    target_include_directories(sms_user_auth_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
    add_test(NAME sms_user_auth COMMAND sms_user_auth_test)

    add_executable(sms_grade_stats_test
        tests/test_grade_stats.cpp
    )
    target_link_libraries(sms_grade_stats_test PRIVATE sms_core)
    add_test(NAME sms_grade_stats COMMAND sms_grade_stats_test)
endif()
