#include "ClinicSystem.h"
#include "../exceptions/AppException.h"

#include <filesystem>
#include <system_error>

namespace clinic {

// ============================================================
// КОНСТРУКТОР
// ============================================================

ClinicSystem::ClinicSystem(const std::string& dataDirectory)
    : dataDirectory(dataDirectory) {

    if (this->dataDirectory.empty()) {
        throw StorageException(
            "Путь к папке данных пуст"
        );
    }

    std::error_code error;

    std::filesystem::create_directories(
        this->dataDirectory,
        error
    );

    if (error) {
        throw StorageException(
            "Не удалось создать папку данных"
        );
    }

    loadData();
}



} // namespace clinic
