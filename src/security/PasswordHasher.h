#pragma once

#include <string>

namespace clinic {

class PasswordHasher {
public:
    static std::string hash(const std::string& password);
    static bool verify(const std::string& password, const std::string& storedHash);
};

} // namespace clinic
