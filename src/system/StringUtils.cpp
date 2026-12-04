#include "StringUtils.h"

namespace clinic::detail {

std::string normalizeCase(const std::string& value) {
    std::string result = value;
    for (std::size_t i = 0; i < result.size(); ++i) {
        const unsigned char first = static_cast<unsigned char>(result[i]);
        if (first >= 'A' && first <= 'Z') {
            result[i] = static_cast<char>(first + ('a' - 'A'));
        } else if (first == 0xD0 && i + 1 < result.size()) {
            const unsigned char second = static_cast<unsigned char>(result[i + 1]);
            if (second >= 0x90 && second <= 0x9F) {
                result[i + 1] = static_cast<char>(second + 0x20);
            } else if (second >= 0xA0 && second <= 0xAF) {
                result[i] = static_cast<char>(0xD1);
                result[i + 1] = static_cast<char>(second - 0x20);
            } else if (second == 0x81) {
                result[i] = static_cast<char>(0xD1);
                result[i + 1] = static_cast<char>(0x91);
            }
        }
    }
    return result;
}

bool isValidLogin(const std::string& login) {
    if (login.empty()) return false;
    for (const unsigned char character : login) {
        const bool isLatinLetter =
            (character >= 'A' && character <= 'Z') ||
            (character >= 'a' && character <= 'z');
        const bool isDigit = character >= '0' && character <= '9';
        if (!isLatinLetter && !isDigit && character != '_' && character != '-') {
            return false;
        }
    }
    return true;
}

} // namespace clinic::detail
