#include "AppException.h"

namespace clinic {

    AppException::AppException(const std::string& message)
        : std::runtime_error(message) {
    }

    ValidationException::ValidationException(const std::string& message)
        : AppException(message) {
    }

    NotFoundException::NotFoundException(const std::string& message)
        : AppException(message) {
    }

    ConflictException::ConflictException(const std::string& message)
        : AppException(message) {
    }

    AccessDeniedException::AccessDeniedException(const std::string& message)
        : AppException(message) {
    }

    StorageException::StorageException(const std::string& message)
        : AppException(message) {
    }

}