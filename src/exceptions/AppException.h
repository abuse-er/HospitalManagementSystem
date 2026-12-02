#pragma once

#include <stdexcept>
#include <string>

namespace clinic {

    // Базовое исключение приложения
    class AppException : public std::runtime_error {
    public:
        explicit AppException(const std::string& message);
    };

    // Ошибка проверки данных
    class ValidationException : public AppException {
    public:
        explicit ValidationException(const std::string& message);
    };

    // Объект не найден
    class NotFoundException : public AppException {
    public:
        explicit NotFoundException(const std::string& message);
    };

    // Конфликт данных
    class ConflictException : public AppException {
    public:
        explicit ConflictException(const std::string& message);
    };

    // Недостаточно прав
    class AccessDeniedException : public AppException {
    public:
        explicit AccessDeniedException(const std::string& message);
    };

    // Ошибка работы с файлами
    class StorageException : public AppException {
    public:
        explicit StorageException(const std::string& message);
    };

}