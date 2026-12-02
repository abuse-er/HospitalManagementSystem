#pragma once

#include "../exceptions/AppException.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace clinic {

// Универсальное текстовое хранилище для коллекций объектов одного типа.
// Parser считывает один объект из строки, Formatter записывает один объект в поток.
template <typename T>
class FileStorage {
private:
    std::filesystem::path filePath;

public:
    explicit FileStorage(const std::string& fileName)
        : filePath(fileName) {
        if (fileName.empty()) {
            throw StorageException("Имя файла хранилища не может быть пустым");
        }
    }

    template <typename Parser>
    std::vector<T> load(Parser parser) const {
        std::error_code error;
        const bool fileExists = std::filesystem::exists(filePath, error);

        if (error) {
            throw StorageException(
                "Не удалось проверить наличие файла " + filePath.string() +
                ": " + error.message()
            );
        }

        // Отсутствующий файл при первом запуске означает пустую коллекцию.
        if (!fileExists) {
            return {};
        }

        std::ifstream file(filePath);
        if (!file.is_open()) {
            throw StorageException(
                "Не удалось открыть файл для чтения: " + filePath.string()
            );
        }

        std::vector<T> records;
        std::string line;
        std::size_t lineNumber = 0;

        while (std::getline(file, line)) {
            ++lineNumber;

            if (line.empty()) {
                continue;
            }

            std::istringstream recordStream(line);

            try {
                T record = parser(recordStream);

                // После разбора объекта в строке не должно оставаться данных.
                recordStream >> std::ws;
                if (!recordStream.eof()) {
                    throw StorageException(
                        "Лишние данные в строке " + std::to_string(lineNumber) +
                        " файла " + filePath.string()
                    );
                }

                records.push_back(std::move(record));
            }
            catch (const StorageException&) {
                throw;
            }
            catch (const std::exception& exception) {
                throw StorageException(
                    "Ошибка разбора строки " + std::to_string(lineNumber) +
                    " файла " + filePath.string() + ": " + exception.what()
                );
            }
        }

        if (file.bad()) {
            throw StorageException(
                "Ошибка чтения файла: " + filePath.string()
            );
        }

        return records;
    }

    template <typename Formatter>
    void save(const std::vector<T>& records, Formatter formatter) const {
        // Сначала записываем во временный файл, чтобы не испортить прежний
        // файл, если сериализация или запись завершится ошибкой.
        std::filesystem::path temporaryPath = filePath;
        temporaryPath += ".tmp";

        {
            std::ofstream file(temporaryPath, std::ios::out | std::ios::trunc);
            if (!file.is_open()) {
                throw StorageException(
                    "Не удалось открыть временный файл для записи: " +
                    temporaryPath.string()
                );
            }

            try {
                for (const T& record : records) {
                    formatter(file, record);
                    file << '\n';

                    if (!file) {
                        throw StorageException(
                            "Ошибка записи во временный файл: " +
                            temporaryPath.string()
                        );
                    }
                }

                file.flush();
                if (!file) {
                    throw StorageException(
                        "Ошибка сброса данных во временный файл: " +
                        temporaryPath.string()
                    );
                }
            }
            catch (...) {
                file.close();
                std::error_code ignored;
                std::filesystem::remove(temporaryPath, ignored);
                throw;
            }

            file.close();
            if (file.fail()) {
                std::error_code ignored;
                std::filesystem::remove(temporaryPath, ignored);
                throw StorageException(
                    "Ошибка закрытия временного файла: " +
                    temporaryPath.string()
                );
            }
        }

        std::error_code error;
        const bool destinationExists = std::filesystem::exists(filePath, error);
        if (error) {
            std::error_code ignored;
            std::filesystem::remove(temporaryPath, ignored);
            throw StorageException(
                "Не удалось проверить файл " + filePath.string() +
                ": " + error.message()
            );
        }

        std::filesystem::path backupPath = filePath;
        backupPath += ".bak";
        bool backupCreated = false;

        if (destinationExists) {
            std::filesystem::remove(backupPath, error);
            error.clear();
            std::filesystem::rename(filePath, backupPath, error);
            if (error) {
                std::error_code ignored;
                std::filesystem::remove(temporaryPath, ignored);
                throw StorageException(
                    "Не удалось подготовить замену файла " + filePath.string() +
                    ": " + error.message()
                );
            }
            backupCreated = true;
        }

        std::filesystem::rename(temporaryPath, filePath, error);
        if (error) {
            const std::string renameError = error.message();
            if (backupCreated) {
                std::error_code restoreError;
                std::filesystem::rename(backupPath, filePath, restoreError);
            }

            std::error_code ignored;
            std::filesystem::remove(temporaryPath, ignored);
            throw StorageException(
                "Не удалось завершить сохранение файла " + filePath.string() +
                ": " + renameError
            );
        }

        if (backupCreated) {
            std::error_code ignored;
            std::filesystem::remove(backupPath, ignored);
        }
    }
};

} // namespace clinic
