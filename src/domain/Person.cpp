#include "Person.h"
#include "TableFormat.h"

#include <iomanip>
#include <iostream>
#include <ostream>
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

void Patient::displayInfo() const {
    std::cout << *this << '\n';
}

std::ostream& operator<<(std::ostream& out, const Patient& patient) {
    writeTableCell(out, patient.getId(), 5); out << " | ";
    writeTableCell(out, patient.getFullName(), 26); out << " | ";
    writeTableCell(out, patient.getBirthDate().toDateString(), 13); out << " | ";
    writeTableCell(out, patient.getPhone(), 16); out << " | ";
    out << patient.getAddress();
    return out;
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

const std::string& Doctor::getSpecialization() const {
    return specialization;
}

void Doctor::displayInfo() const {
    std::cout << *this << '\n';
}

std::ostream& operator<<(std::ostream& out, const Doctor& doctor) {
    writeTableCell(out, doctor.getId(), 5); out << " | ";
    writeTableCell(out, doctor.getFullName(), 26); out << " | ";
    writeTableCell(out, doctor.getBirthDate().toDateString(), 13); out << " | ";
    writeTableCell(out, doctor.getPhone(), 16); out << " | ";
    writeTableCell(out, doctor.getEmploymentStatus() ? "работает" : "не работает", 14); out << " | ";
    writeTableCell(out, doctor.getQualification(), 20); out << " | ";
    out << doctor.getSpecialization();
    return out;
}

}
