#include "ClinicSystem.h"

namespace clinic {

// ============================================================
// ПОЛУЧЕНИЕ КОЛЛЕКЦИЙ
// ============================================================

const std::vector<Patient>& ClinicSystem::getPatients() const {
    requireStaff();
    return patients;
}


const std::vector<Doctor>& ClinicSystem::getDoctors() const {
    requireStaff();
    return doctors;
}


const std::vector<User>& ClinicSystem::getUsers() const {
    requireAdministrator();
    return users;
}


const std::vector<Appointment>& ClinicSystem::getAppointments() const {
    requireStaff();
    return appointments;
}



} // namespace clinic
