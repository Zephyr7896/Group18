#include "sms/PasswordHasher.hpp"

#include <cstdint>
#include <iomanip>
#include <sstream>

namespace sms {
namespace {

std::uint64_t fnv1a(const std::string& data, std::uint64_t seed) {
    std::uint64_t hash = seed;
    for (const unsigned char byte : data) {
        hash ^= static_cast<std::uint64_t>(byte);
        hash *= 1099511628211ULL;
    }
    return hash;
}

std::string hex64(std::uint64_t value) {
    std::ostringstream out;
    out << std::hex << std::setw(16) << std::setfill('0') << value;
    return out.str();
}

} // namespace

std::string hashPassword(const std::string& userId, const std::string& password) {
    const std::string material = userId + "::" + password;
    const std::uint64_t first = fnv1a(material, 1469598103934665603ULL);
    const std::uint64_t second = fnv1a("sms-salt::" + material, 1099511628211ULL);
    return hex64(first) + hex64(second);
}

bool verifyPassword(const std::string& userId, const std::string& password, const std::string& expectedHash) {
    return hashPassword(userId, password) == expectedHash;
}

} // namespace sms
