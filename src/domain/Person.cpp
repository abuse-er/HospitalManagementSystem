#include "Person.h"

#include <iostream>
#include <stdexcept>
#include <utility>

namespace clinic {

Person::Person(int id,
               const std::string& fullName,
               const DateTime& birthDate,
               const std::string& phone)
    : id(id),
      fullName(fullName),
      birthDate(birthDate),
      phone(phone) {
    if (id <= 0) {
        throw std::invalid_argument("Идентификатор человека должен быть положительным");
    }
    if (fullName.empty()) {
        throw std::invalid_argument("ФИО не может быть пустым");
    }
    if (!birthDate.isValid()) {
        throw std::invalid_argument("Некорректная дата рождения");
    }
}

int Person::getId() const {
    return id;
}

const std::string& Person::getFullName() const {
    return fullName;
}

const DateTime& Person::getBirthDate() const {
    return birthDate;
}

const std::string& Person::getPhone() const {
    return phone;
}

void Person::setFullName(const std::string& fullName) {
    if (fullName.empty()) {
        throw std::invalid_argument("ФИО не может быть пустым");
    }
    this->fullName = fullName;
}

void Person::setBirthDate(const DateTime& birthDate) {
    if (!birthDate.isValid()) {
        throw std::invalid_argument("Некорректная дата рождения");
    }
    this->birthDate = birthDate;
}

void Person::setPhone(const std::string& phone) {
    this->phone = phone;
}

Patient::Patient(int id,
                 const std::string& fullName,
                 const DateTime& birthDate,
                 const std::string& phone,
                 const std::string& address)
    : Person(id, fullName, birthDate, phone),
      address(address) {
}

const std::string& Patient::getAddress() const {
    return address;
}

void Patient::setAddress(const std::string& address) {
    this->address = address;
}

void Patient::displayInfo() const {
    std::cout << "Пациент №" << getId() << '\n'
              << "ФИО: " << getFullName() << '\n'
              << "Дата рождения: " << getBirthDate().toDateString() << '\n'
              << "Телефон: " << getPhone() << '\n'
              << "Адрес: " << address << '\n';
}

Employee::Employee(int id,
                   const std::string& fullName,
                   const DateTime& birthDate,
                   const std::string& phone,
                   bool employmentStatus)
    : Person(id, fullName, birthDate, phone),
      employmentStatus(employmentStatus) {
}

bool Employee::getEmploymentStatus() const {
    return employmentStatus;
}

void Employee::setEmploymentStatus(bool employmentStatus) {
    this->employmentStatus = employmentStatus;
}

Doctor::Doctor(int id,
               const std::string& fullName,
               const DateTime& birthDate,
               const std::string& phone,
               bool employmentStatus,
               const std::string& qualification,
               const std::string& specialization)
    : Employee(id, fullName, birthDate, phone, employmentStatus),
      qualification(qualification),
      specialization(specialization) {
    if (qualification.empty()) {
        throw std::invalid_argument("Квалификация не может быть пустой");
    }
    if (specialization.empty()) {
        throw std::invalid_argument("Специализация не может быть пустой");
    }
}

const std::string& Doctor::getQualification() const {
    return qualification;
}

void Doctor::setQualification(const std::string& qualification) {
    if (qualification.empty()) {
        throw std::invalid_argument("Квалификация не может быть пустой");
    }
    this->qualification = qualification;
}

const std::string& Doctor::getSpecialization() const {
    return specialization;
}

void Doctor::setSpecialization(const std::string& specialization) {
    if (specialization.empty()) {
        throw std::invalid_argument("Специализация не может быть пустой");
    }
    this->specialization = specialization;
}

void Doctor::displayInfo() const {
    std::cout << "Врач №" << getId() << '\n'
              << "ФИО: " << getFullName() << '\n'
              << "Дата рождения: " << getBirthDate().toDateString() << '\n'
              << "Телефон: " << getPhone() << '\n'
              << "Статус: " << (getEmploymentStatus() ? "работает" : "не работает") << '\n'
              << "Квалификация: " << getQualification() << '\n'
              << "Специализация: " << specialization << '\n';
}

}
