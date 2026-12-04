cmake_minimum_required(VERSION 3.20)
project(HospitalManagementSystem LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(HospitalManagementSystem
    src/main.cpp
    src/domain/Person.cpp
    src/domain/DateTime.cpp
    src/domain/User.cpp
    src/domain/Appointment.cpp
        src/presentation/Menu.cpp
        src/exceptions/AppException.cpp
        src/factories/PersonFactory.cpp
        src/system/ClinicSystemStorage.cpp
        src/system/ClinicSystemCollections.cpp
        src/system/ClinicSystemReports.cpp
        src/system/StringUtils.cpp
        src/system/ClinicSystemAuth.cpp
        src/system/ClinicSystemPatients.cpp
        src/system/ClinicSystemDoctors.cpp
        src/system/ClinicSystemAppointments.cpp
        src/system/ClinicReport.cpp
        src/security/PasswordHasher.cpp
        src/domain/AppointmentRequest.cpp
)

find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(SODIUM QUIET IMPORTED_TARGET libsodium)
endif()

if(TARGET PkgConfig::SODIUM)
    set(SODIUM_TARGET PkgConfig::SODIUM)
else()
    find_path(SODIUM_INCLUDE_DIR sodium.h REQUIRED)
    find_library(SODIUM_LIBRARY NAMES sodium libsodium REQUIRED)
    add_library(Sodium::Sodium UNKNOWN IMPORTED)
    set_target_properties(Sodium::Sodium PROPERTIES
        IMPORTED_LOCATION "${SODIUM_LIBRARY}"
        INTERFACE_INCLUDE_DIRECTORIES "${SODIUM_INCLUDE_DIR}"
    )
    set(SODIUM_TARGET Sodium::Sodium)
endif()

target_include_directories(HospitalManagementSystem PRIVATE src)
target_link_libraries(HospitalManagementSystem PRIVATE ${SODIUM_TARGET})
if(MINGW)
    target_link_options(HospitalManagementSystem PRIVATE
        -static
        -static-libgcc
        -static-libstdc++
    )
endif()

if(MSVC)
    target_compile_options(HospitalManagementSystem PRIVATE /utf-8)
endif()

