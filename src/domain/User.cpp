#include "User.h"

#include <iomanip>
#include <ostream>
#include <stdexcept>

namespace clinic {

namespace {

bool isValidRole(Role role) {
    return role == Role::Administrator ||
           role == Role::Doctor ||
           role == Role::Patient;
}

}

User::User(const std::string& login,
           const std::string& passwordHash,
           Role role,
           int doctorId,
           int patientId)
    : login(login),
      passwordHash(passwordHash),
      role(role),
      doctorId(doctorId),
      patientId(patientId) {
    if (login.empty()) {
        throw std::invalid_argument("Логин не может быть пустым");
    }
    if (passwordHash.empty()) {
        throw std::invalid_argument("Хеш пароля не может быть пустым");
    }
    if (!isValidRole(role)) {
        throw std::invalid_argument("Неизвестная роль пользователя");
    }

    if (role == Role::Doctor && doctorId <= 0) {
        throw std::invalid_argument("Для врача необходимо указать положительный doctorId");
    }
    if (role != Role::Doctor && doctorId != 0) {
        throw std::invalid_argument("Для этой роли doctorId должен быть равен 0");
    }
    if (role == Role::Patient && patientId <= 0) {
        throw std::invalid_argument("Для пациента необходимо указать положительный patientId");
    }
    if (role != Role::Patient && patientId != 0) {
        throw std::invalid_argument("Для этой роли patientId должен быть равен 0");
    }
}

const std::string& User::getLogin() const {
    return login;
}

const std::string& User::getPasswordHash() const {
    return passwordHash;
}

Role User::getRole() const {
    return role;
}

int User::getDoctorId() const {
    return doctorId;
}

int User::getPatientId() const {
    return patientId;
}

void User::setPasswordHash(const std::string& passwordHash) {
    if (passwordHash.empty()) {
        throw std::invalid_argument("Хеш пароля не может быть пустым");
    }
    this->passwordHash = passwordHash;
}

std::ostream& operator<<(std::ostream& out, const User& user) {
    const char* role = "Неизвестно";
    switch (user.role) {
        case Role::Administrator: role = "Администратор"; break;
        case Role::Doctor: role = "Врач"; break;
        case Role::Patient: role = "Пациент"; break;
    }

    out << std::left << std::setw(24) << user.login << " | "
        << std::setw(16) << role;
    if (user.role == Role::Doctor) out << " | " << user.doctorId;
    else if (user.role == Role::Patient) out << " | " << user.patientId;
    return out;
}

}
