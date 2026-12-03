#include "PasswordHasher.h"

#include "../exceptions/AppException.h"

#include <cstdint>
#include <iomanip>
#include <sstream>
#include <vector>
#include <stdexcept>

#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#endif

namespace clinic {
namespace {

constexpr std::uint32_t PASSWORD_KDF_ITERATIONS = 200000;

#ifdef _WIN32
std::string toHex(const UCHAR* bytes, std::size_t length) {
    std::ostringstream result;
    result << std::hex << std::setfill('0');
    for (std::size_t i = 0; i < length; ++i)
        result << std::setw(2) << static_cast<unsigned int>(bytes[i]);
    return result.str();
}

bool fromHex(const std::string& text, std::vector<UCHAR>& bytes) {
    if (text.empty() || text.size() % 2 != 0) return false;
    bytes.clear();
    bytes.reserve(text.size() / 2);
    for (std::size_t i = 0; i < text.size(); i += 2) {
        unsigned int value = 0;
        std::istringstream input(text.substr(i, 2));
        if (!(input >> std::hex >> value) || value > 255) return false;
        bytes.push_back(static_cast<UCHAR>(value));
    }
    return true;
}

bool deriveKey(const std::string& password, const std::vector<UCHAR>& salt,
               ULONG iterations, std::vector<UCHAR>& key) {
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM,
                                    nullptr, BCRYPT_ALG_HANDLE_HMAC_FLAG) < 0) return false;
    key.assign(32, 0);
    const NTSTATUS status = BCryptDeriveKeyPBKDF2(
        algorithm, reinterpret_cast<PUCHAR>(const_cast<char*>(password.data())),
        static_cast<ULONG>(password.size()), const_cast<PUCHAR>(salt.data()),
        static_cast<ULONG>(salt.size()), iterations, key.data(),
        static_cast<ULONG>(key.size()), 0);
    BCryptCloseAlgorithmProvider(algorithm, 0);
    return status >= 0;
}
#endif

} // namespace

std::string PasswordHasher::hash(const std::string& password) {
    if (password.empty()) throw ValidationException("Пароль не может быть пустым");
#ifdef _WIN32
    std::vector<UCHAR> salt(16), key;
    if (BCryptGenRandom(nullptr, salt.data(), static_cast<ULONG>(salt.size()),
                        BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0 ||
        !deriveKey(password, salt, PASSWORD_KDF_ITERATIONS, key)) {
        throw StorageException("Не удалось безопасно обработать пароль");
    }
    return "pbkdf2_sha256$" + std::to_string(PASSWORD_KDF_ITERATIONS) +
           "$" + toHex(salt.data(), salt.size()) + "$" + toHex(key.data(), key.size());
#else
    throw StorageException("Хеширование паролей в этой ОС не настроено");
#endif
}

bool PasswordHasher::verify(const std::string& password, const std::string& storedHash) {
    if (password.empty()) return false;
    if (storedHash.rfind("fnv1a64$", 0) == 0) {
        constexpr std::uint64_t OFFSET_BASIS = 14695981039346656037ULL;
        constexpr std::uint64_t FNV_PRIME = 1099511628211ULL;
        std::uint64_t hash = OFFSET_BASIS;
        for (unsigned char symbol : password) { hash ^= symbol; hash *= FNV_PRIME; }
        std::ostringstream legacy;
        legacy << "fnv1a64$" << std::hex << std::setfill('0') << std::setw(16) << hash;
        return legacy.str() == storedHash;
    }
#ifdef _WIN32
    const std::string prefix = "pbkdf2_sha256$";
    if (storedHash.rfind(prefix, 0) != 0) return false;
    const std::size_t first = storedHash.find('$', prefix.size());
    const std::size_t second = first == std::string::npos ? first : storedHash.find('$', first + 1);
    if (first == std::string::npos || second == std::string::npos) return false;
    ULONG iterations = 0;
    try { iterations = static_cast<ULONG>(std::stoul(storedHash.substr(prefix.size(), first - prefix.size()))); }
    catch (...) { return false; }
    if (iterations < 10000 || iterations > 2000000) return false;
    std::vector<UCHAR> salt, expected, actual;
    if (!fromHex(storedHash.substr(first + 1, second - first - 1), salt) ||
        !fromHex(storedHash.substr(second + 1), expected) || expected.size() != 32 ||
        !deriveKey(password, salt, iterations, actual)) return false;
    unsigned char difference = 0;
    for (std::size_t i = 0; i < expected.size(); ++i) difference |= expected[i] ^ actual[i];
    return difference == 0;
#else
    return false;
#endif
}

} // namespace clinic
