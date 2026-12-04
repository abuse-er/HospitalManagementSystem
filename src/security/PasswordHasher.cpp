#include "PasswordHasher.h"

#include "../exceptions/AppException.h"

#include <sodium.h>

namespace clinic {

std::string PasswordHasher::hash(const std::string& password) {
    if (password.empty()) {
        throw ValidationException("Пароль не может быть пустым");
    }

    if (sodium_init() < 0) {
        throw StorageException("Не удалось инициализировать библиотеку хеширования");
    }

    char encodedHash[crypto_pwhash_STRBYTES] = {};
    if (crypto_pwhash_str(
            encodedHash,
            password.c_str(),
            static_cast<unsigned long long>(password.size()),
            crypto_pwhash_OPSLIMIT_INTERACTIVE,
            crypto_pwhash_MEMLIMIT_INTERACTIVE) != 0) {
        throw StorageException("Не удалось безопасно обработать пароль");
    }

    return encodedHash;
}

bool PasswordHasher::verify(const std::string& password, const std::string& storedHash) {
    if (password.empty() || storedHash.empty()) {
        return false;
    }

    if (sodium_init() < 0) {
        throw StorageException("Не удалось инициализировать библиотеку хеширования");
    }

    return crypto_pwhash_str_verify(
        storedHash.c_str(),
        password.c_str(),
        static_cast<unsigned long long>(password.size())) == 0;
}

} // namespace clinic
