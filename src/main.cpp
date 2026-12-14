#include "sms/ui/ConsoleApp.hpp"

#include <filesystem>
#include <iostream>
#include <string>

#ifdef _WIN32
#include <windows.h>
#endif

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif

    std::filesystem::path dataDir = "data";
    if (argc > 1) {
        const std::string argument = argv[1];
        if (argument == "--help" || argument == "-h") {
            std::cout << "用法：student_manager [数据目录]\n"
                      << "  数据目录默认是当前目录下的 data，不存在时会生成演示数据。\n";
            return 0;
        }
        dataDir = argument;
    }

    sms::ConsoleApp app(dataDir);
    return app.run();
}
