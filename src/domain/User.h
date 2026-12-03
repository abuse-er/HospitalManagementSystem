#pragma once

#include "../enums/Role.h"

#include <iosfwd>
#include <string>

namespace clinic {

class User {
private:
    std::string login;
    std::string passwordHash;
    Role role;
    int doctorId = 0;
    int patientId = 0;

public:
    // doctorId = 0 для администратора и регистратора.
    // Для врача doctorId должен быть положительным.
    User(const std::string& login,
         const std::string& passwordHash,
         Role role,
         int doctorId = 0,
         int patientId = 0);

    const std::string& getLogin() const;
    const std::string& getPasswordHash() const;
    Role getRole() const;
    int getDoctorId() const;
    int getPatientId() const;

    void setPasswordHash(const std::string& passwordHash);

    friend std::ostream& operator<<(std::ostream& out, const User& user);
};

}
