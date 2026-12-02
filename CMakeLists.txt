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
        src/exceptions/AppException.h
        src/exceptions/AppException.cpp
        src/storage/FileStorage.h
        src/factories/PersonFactory.h
        src/factories/PersonFactory.cpp
        src/system/ClinicSystem.cpp
)

target_include_directories(HospitalManagementSystem PRIVATE src)
if(WIN32)
    target_link_libraries(HospitalManagementSystem PRIVATE bcrypt)
endif()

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
