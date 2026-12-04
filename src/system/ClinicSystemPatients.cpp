#include "ClinicSystem.h"
#include "StringUtils.h"
#include "../exceptions/AppException.h"

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

namespace clinic {
namespace {


template <typename Collection, typename Predicate>
auto filterItems(const Collection& items, Predicate predicate)
    -> std::vector<typename Collection::value_type> {
    std::vector<typename Collection::value_type> result;
    for (const auto& item : items) {
        if (predicate(item)) result.push_back(item);
    }
    return result;
}

template <typename Collection, typename NameGetter>
auto searchByName(const Collection& items, const std::string& query, NameGetter getName)
    -> std::vector<typename Collection::value_type> {
    if (query.empty()) return {};
    const std::string normalizedQuery = detail::normalizeCase(query);
    return filterItems(items, [&normalizedQuery, &getName](const auto& item) {
        return detail::normalizeCase(getName(item)).find(normalizedQuery) != std::string::npos;
    });
}

template <typename Collection, typename Comparator>
void sortItems(Collection& items, Comparator comparator) {
    std::sort(items.begin(), items.end(), comparator);
}

} // namespace

// ============================================================
// ПАЦИЕНТЫ
// ============================================================

void ClinicSystem::addPatient(const Patient& patient) {
    requireStaff();

    if (patient.getId() <= 0) {
        throw ValidationException(
            "ID пациента должен быть положительным"
        );
    }

    if (!patient.getBirthDate().isValid()) {
        throw ValidationException(
            "Некорректная дата рождения пациента"
        );
    }

    if (findPatientByIdUnchecked(patient.getId()) != nullptr) {
        throw ConflictException(
            "Пациент с таким ID уже существует"
        );
    }

    patients.push_back(patient);

    try {
        savePatients();
    }
    catch (...) {
        patients.pop_back();
        throw;
    }
}


void ClinicSystem::updatePatient(
    int id,
    const Patient& patient
) {
    requireStaff();

    if (patient.getId() != id) {
        throw ValidationException(
            "ID пациента изменять нельзя"
        );
    }

    auto it = std::find_if(
        patients.begin(),
        patients.end(),
        [id](const Patient& item) {
            return item.getId() == id;
        }
    );

    if (it == patients.end()) {
        throw NotFoundException(
            "Пациент не найден"
        );
    }

    if (!patient.getBirthDate().isValid()) {
        throw ValidationException(
            "Некорректная дата рождения"
        );
    }

    const Patient previous = *it;
    *it = patient;

    try {
        savePatients();
    }
    catch (...) {
        *it = previous;
        throw;
    }
}


void ClinicSystem::deletePatient(int id) {
    requireStaff();

    auto it = std::find_if(
        patients.begin(),
        patients.end(),
        [id](const Patient& patient) {
            return patient.getId() == id;
        }
    );

    if (it == patients.end()) {
        throw NotFoundException(
            "Пациент не найден"
        );
    }

    const bool hasAppointments = std::any_of(
        appointments.begin(),
        appointments.end(),
        [id](const Appointment& appointment) {
            return appointment.getPatientId() == id;
        }
    );
    if (hasAppointments) {
        throw ConflictException("Нельзя удалить пациента с существующими приёмами");
    }

    const bool hasAccount = std::any_of(users.begin(), users.end(), [id](const User& user) {
        return user.getRole() == Role::Patient && user.getPatientId() == id;
    });
    if (hasAccount) {
        throw ConflictException("Сначала удалите учётную запись пациента");
    }

    const bool hasRequests = std::any_of(appointmentRequests.begin(), appointmentRequests.end(),
        [id](const AppointmentRequest& request) {
            return request.getPatientId() == id;
        });
    if (hasRequests) {
        throw ConflictException("Нельзя удалить пациента со связанными заявками");
    }

    const std::size_t position =
        static_cast<std::size_t>(
            std::distance(patients.begin(), it)
        );

    const Patient removed = *it;

    patients.erase(it);

    try {
        savePatients();
    }
    catch (...) {
        patients.insert(
            patients.begin() + static_cast<std::ptrdiff_t>(position),
            removed
        );
        throw;
    }
}


const Patient* ClinicSystem::findPatientById(int id) const {
    const Patient* patient = findPatientByIdUnchecked(id);

    if (patient == nullptr) {
        return nullptr;
    }

    requirePatientAccess(id);

    return patient;
}


std::vector<Patient> ClinicSystem::searchPatientsByName(
    const std::string& query
) const {
    const User& user = requireAuthenticatedUser();

    std::vector<Patient> result;

    if (query.empty()) {
        return result;
    }

    std::vector<Patient> available;
    if (user.getRole() == Role::Doctor) {
        for (const Patient& patient : patients) {
            const bool hasAppointment = std::any_of(
                appointments.begin(), appointments.end(),
                [&user, &patient](const Appointment& appointment) {
                    return appointment.getDoctorId() == user.getDoctorId() &&
                           appointment.getPatientId() == patient.getId();
                }
            );
            if (hasAppointment) available.push_back(patient);
        }
    } else if (user.getRole() == Role::Patient) {
        const Patient* patient = findPatientByIdUnchecked(user.getPatientId());
        if (patient != nullptr) available.push_back(*patient);
    } else {
        available = patients;
    }

    return searchByName(available, query, [](const Patient& patient) -> const std::string& {
        return patient.getFullName();
    });
}


void ClinicSystem::sortPatientsByName() {
    requireStaff();

    std::vector<Patient> previous = patients;

    sortItems(patients, [](const Patient& left, const Patient& right) {
        const std::string leftName = detail::normalizeCase(left.getFullName());
        const std::string rightName = detail::normalizeCase(right.getFullName());
        if (leftName == rightName) return left.getId() < right.getId();
        return leftName < rightName;
    });

    try {
        savePatients();
    }
    catch (...) {
        patients.swap(previous);
        throw;
    }
}


} // namespace clinic
