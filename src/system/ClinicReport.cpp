#include "ClinicReport.h"

#include "../exceptions/AppException.h"

#include <sstream>
#include <tuple>
#include <unordered_map>

namespace clinic {
namespace {

int compareDates(const DateTime& left, const DateTime& right) {
    const auto leftDate = std::make_tuple(left.getYear(), left.getMonth(), left.getDay());
    const auto rightDate = std::make_tuple(right.getYear(), right.getMonth(), right.getDay());
    if (leftDate < rightDate) return -1;
    if (rightDate < leftDate) return 1;
    return 0;
}

bool isDateBetween(const DateTime& value, const DateTime& from, const DateTime& to) {
    return compareDates(value, from) >= 0 && compareDates(value, to) <= 0;
}

} // namespace

std::string ClinicReport::patients(const std::vector<Patient>& patients) {
    std::ostringstream report;
    report << "ОТЧЁТ ПО ПАЦИЕНТАМ\n"
           << "Всего пациентов: " << patients.size() << "\n\n";
    for (const Patient& patient : patients) {
        report << "ID: " << patient.getId() << '\n'
               << "ФИО: " << patient.getFullName() << '\n'
               << "Дата рождения: " << patient.getBirthDate().toDateString() << '\n'
               << "Телефон: " << patient.getPhone() << '\n'
               << "Адрес: " << patient.getAddress() << "\n\n";
    }
    return report.str();
}

std::string ClinicReport::doctors(const std::vector<Doctor>& doctors) {
    std::ostringstream report;
    report << "ОТЧЁТ ПО ВРАЧАМ\n"
           << "Всего врачей: " << doctors.size() << "\n\n";
    for (const Doctor& doctor : doctors) {
        report << "ID: " << doctor.getId() << '\n'
               << "ФИО: " << doctor.getFullName() << '\n'
               << "Телефон: " << doctor.getPhone() << '\n'
               << "Статус: " << (doctor.getEmploymentStatus() ? "работает" : "не работает") << '\n'
               << "Квалификация: " << doctor.getQualification() << '\n'
               << "Специализация: " << doctor.getSpecialization() << "\n\n";
    }
    return report.str();
}

std::string ClinicReport::appointments(const std::vector<Appointment>& appointments,
                                      const std::vector<Patient>& patients,
                                      const std::vector<Doctor>& doctors,
                                      const DateTime& date) {
    std::unordered_map<int, const Patient*> patientsById;
    patientsById.reserve(patients.size());
    for (const Patient& patient : patients) patientsById.emplace(patient.getId(), &patient);

    std::unordered_map<int, const Doctor*> doctorsById;
    doctorsById.reserve(doctors.size());
    for (const Doctor& doctor : doctors) doctorsById.emplace(doctor.getId(), &doctor);

    std::ostringstream report;
    report << "ОТЧЁТ ПО ПРИЁМАМ ЗА " << date.toDateString() << '\n';
    std::size_t count = 0;
    for (const Appointment& appointment : appointments) {
        if (compareDates(appointment.getDateTime(), date) == 0) ++count;
    }
    report << "Количество приёмов: " << count << "\n\n";

    for (const Appointment& appointment : appointments) {
        if (compareDates(appointment.getDateTime(), date) != 0) continue;
        const auto patient = patientsById.find(appointment.getPatientId());
        const auto doctor = doctorsById.find(appointment.getDoctorId());
        report << "Приём №" << appointment.getId() << '\n'
               << "Время: " << appointment.getDateTime().toDateTimeString() << '\n'
               << "Пациент: " << (patient != patientsById.end() ? patient->second->getFullName() : "не найден") << '\n'
               << "Врач: " << (doctor != doctorsById.end() ? doctor->second->getFullName() : "не найден") << "\n\n";
    }
    return report.str();
}

std::string ClinicReport::doctorLoad(const std::vector<Doctor>& doctors,
                                     const std::vector<Appointment>& appointments,
                                     const DateTime& from,
                                     const DateTime& to) {
    if (!from.isValid() || !to.isValid()) throw ValidationException("Некорректные даты отчёта");
    if (compareDates(from, to) > 0) throw ValidationException("Начальная дата позже конечной");

    std::ostringstream report;
    report << "ОТЧЁТ ПО ЗАГРУЗКЕ ВРАЧЕЙ\n"
           << "Период: " << from.toDateString() << " - " << to.toDateString() << "\n\n";

    std::unordered_map<int, std::size_t> counts;
    for (const Appointment& appointment : appointments) {
        if (isDateBetween(appointment.getDateTime(), from, to)) ++counts[appointment.getDoctorId()];
    }
    for (const Doctor& doctor : doctors) {
        report << doctor.getFullName() << " (" << doctor.getSpecialization() << "): "
               << counts[doctor.getId()] << " приём(ов)\n";
    }
    return report.str();
}

} // namespace clinic
