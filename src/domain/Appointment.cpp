#include "Appointment.h"

#include <istream>
#include <ostream>
#include <stdexcept>

namespace clinic {

Appointment::Appointment(int id,
                         int patientId,
                         int doctorId,
                         const DateTime& dateTime)
    : id(id),
      patientId(patientId),
      doctorId(doctorId),
      dateTime(dateTime) {
    if (id <= 0) {
        throw std::invalid_argument("ID приёма должен быть положительным");
    }
    if (patientId <= 0) {
        throw std::invalid_argument("ID пациента должен быть положительным");
    }
    if (doctorId <= 0) {
        throw std::invalid_argument("ID врача должен быть положительным");
    }
    if (!dateTime.isValid()) {
        throw std::invalid_argument("Некорректная дата и время приёма");
    }
}

int Appointment::getId() const {
    return id;
}

int Appointment::getPatientId() const {
    return patientId;
}

int Appointment::getDoctorId() const {
    return doctorId;
}

const DateTime& Appointment::getDateTime() const {
    return dateTime;
}

void Appointment::setPatientId(int patientId) {
    if (patientId <= 0) {
        throw std::invalid_argument("ID пациента должен быть положительным");
    }
    this->patientId = patientId;
}

void Appointment::setDoctorId(int doctorId) {
    if (doctorId <= 0) {
        throw std::invalid_argument("ID врача должен быть положительным");
    }
    this->doctorId = doctorId;
}

void Appointment::setDateTime(const DateTime& dateTime) {
    if (!dateTime.isValid()) {
        throw std::invalid_argument("Некорректная дата и время приёма");
    }
    this->dateTime = dateTime;
}

std::ostream& operator<<(std::ostream& out,
                         const Appointment& appointment) {
    out << appointment.id << ' '
        << appointment.patientId << ' '
        << appointment.doctorId << ' '
        << appointment.dateTime;
    return out;
}

std::istream& operator>>(std::istream& in, Appointment& appointment) {
    int id = 0;
    int patientId = 0;
    int doctorId = 0;
    DateTime dateTime(2000, 1, 1);

    if (!(in >> id >> patientId >> doctorId >> dateTime)) {
        return in;
    }

    try {
        Appointment parsed(id, patientId, doctorId, dateTime);
        appointment = parsed;
    } catch (const std::invalid_argument&) {
        in.setstate(std::ios::failbit);
    }

    return in;
}

}
