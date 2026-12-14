#pragma once

#include <string>

namespace sms {

// 脚手架阶段使用固定盐的 FNV 哈希，只用于避免在演示数据中保存明文密码。
// 正式交付前应替换为 bcrypt/argon2 等专用密码哈希实现。
std::string hashPassword(const std::string& userId, const std::string& password);
bool verifyPassword(const std::string& userId, const std::string& password, const std::string& expectedHash);

} // namespace sms
