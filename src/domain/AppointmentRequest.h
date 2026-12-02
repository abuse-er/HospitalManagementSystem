#pragma once

#include "DateTime.h"

namespace clinic {

enum class RequestStatus { Pending = 0, Approved = 1, Rejected = 2 };

// Заявка пациента до её подтверждения сотрудником.
class AppointmentRequest {
private:
    int id;
    int patientId;
    int doctorId;
    DateTime dateTime;
    RequestStatus status;

public:
    AppointmentRequest(int id, int patientId, int doctorId,
                       const DateTime& dateTime,
                       RequestStatus status = RequestStatus::Pending)
        : id(id), patientId(patientId), doctorId(doctorId),
          dateTime(dateTime), status(status) {}

    int getId() const { return id; }
    int getPatientId() const { return patientId; }
    int getDoctorId() const { return doctorId; }
    const DateTime& getDateTime() const { return dateTime; }
    RequestStatus getStatus() const { return status; }
    void setStatus(RequestStatus value) { status = value; }
    void setDateTime(const DateTime& value) { dateTime = value; }
    void setDoctorId(int value) { doctorId = value; }
};

}
