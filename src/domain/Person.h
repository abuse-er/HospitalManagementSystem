#pragma once

#include "DateTime.h"

#include <iosfwd>
#include <string>

namespace clinic {

// Абстрактный базовый класс человека.
class Person {
private:
    int id;
    std::string fullName;
    DateTime birthDate;
    std::string phone;

public:
    Person(int id,
           const std::string& fullName,
           const DateTime& birthDate,
           const std::string& phone);

    virtual ~Person() = default;

    int getId() const;
    const std::string& getFullName() const;
    const DateTime& getBirthDate() const;
    const std::string& getPhone() const;

    virtual void displayInfo() const = 0;
};

// Пациент поликлиники.
class Patient : public Person {
private:
    std::string address;

public:
    Patient(int id,
            const std::string& fullName,
            const DateTime& birthDate,
            const std::string& phone,
            const std::string& address);

    const std::string& getAddress() const;
    void setAddress(const std::string& address);

    void displayInfo() const override;
};

std::ostream& operator<<(std::ostream& out, const Patient& patient);

// Сотрудник поликлиники.
class Employee : public Person {
private:
    bool employmentStatus;

public:
    Employee(int id,
             const std::string& fullName,
             const DateTime& birthDate,
             const std::string& phone,
             bool employmentStatus);

    bool getEmploymentStatus() const;
    void setEmploymentStatus(bool employmentStatus);
};

// Врач поликлиники: цепочка наследования Person -> Employee -> Doctor.
class Doctor : public Employee {
private:
    std::string qualification;
    std::string specialization;

public:
    Doctor(int id,
           const std::string& fullName,
           const DateTime& birthDate,
           const std::string& phone,
           bool employmentStatus,
           const std::string& qualification,
           const std::string& specialization);

    const std::string& getQualification() const;
    void setQualification(const std::string& qualification);

    const std::string& getSpecialization() const;
    void setSpecialization(const std::string& specialization);

    void displayInfo() const override;
};

std::ostream& operator<<(std::ostream& out, const Doctor& doctor);

}
