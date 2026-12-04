#include "ClinicSystem.h"
#include "ClinicReport.h"

namespace clinic {

// ============================================================
// ОТЧЁТЫ
// ============================================================

std::string ClinicSystem::createPatientReport() const {
    requireStaff();
    return ClinicReport::patients(patients);
}

std::string ClinicSystem::createDoctorReport() const {
    requireStaff();
    return ClinicReport::doctors(doctors);
}

std::string ClinicSystem::createAppointmentReport(const DateTime& date) const {
    requireStaff();
    return ClinicReport::appointments(appointments, patients, doctors, date);
}

std::string ClinicSystem::createDoctorLoadReport(const DateTime& from,
                                                 const DateTime& to) const {
    requireStaff();
    return ClinicReport::doctorLoad(doctors, appointments, from, to);
}


} // namespace clinic
