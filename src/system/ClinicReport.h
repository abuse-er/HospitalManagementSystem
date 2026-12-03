#pragma once

#include "../domain/Appointment.h"
#include "../domain/Person.h"

#include <string>
#include <vector>

namespace clinic {

class ClinicReport {
public:
    static std::string patients(const std::vector<Patient>& patients);
    static std::string doctors(const std::vector<Doctor>& doctors);
    static std::string appointments(const std::vector<Appointment>& appointments,
                                   const std::vector<Patient>& patients,
                                   const std::vector<Doctor>& doctors,
                                   const DateTime& date);
    static std::string doctorLoad(const std::vector<Doctor>& doctors,
                                  const std::vector<Appointment>& appointments,
                                  const DateTime& from,
                                  const DateTime& to);
};

} // namespace clinic
