#pragma once

#include "DateTime.h"

#include <iosfwd>

namespace clinic {

class Appointment {
private:
    int id;
    int patientId;
    int doctorId;
    DateTime dateTime;

public:
    Appointment(int id,
                int patientId,
                int doctorId,
                const DateTime& dateTime);

    int getId() const;
    int getPatientId() const;
    int getDoctorId() const;
    const DateTime& getDateTime() const;

    void setPatientId(int patientId);
    void setDoctorId(int doctorId);
    void setDateTime(const DateTime& dateTime);

    friend std::ostream& operator<<(std::ostream& out,
                                    const Appointment& appointment);
    friend std::istream& operator>>(std::istream& in,
                                    Appointment& appointment);
};

}
