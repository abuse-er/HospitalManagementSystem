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
// ВРАЧИ
// ============================================================

void ClinicSystem::addDoctor(const Doctor& doctor) {
    requireAdministrator();

    if (doctor.getId() <= 0) {
        throw ValidationException(
            "ID врача должен быть положительным"
        );
    }

    if (!doctor.getBirthDate().isValid()) {
        throw ValidationException(
            "Некорректная дата рождения врача"
        );
    }

    if (findDoctorByIdUnchecked(doctor.getId()) != nullptr) {
        throw ConflictException(
            "Врач с таким ID уже существует"
        );
    }

    doctors.push_back(doctor);

    try {
        saveDoctors();
    }
    catch (...) {
        doctors.pop_back();
        throw;
    }
}


void ClinicSystem::updateDoctor(
    int id,
    const Doctor& doctor
) {
    requireAdministrator();

    if (doctor.getId() != id) {
        throw ValidationException(
            "ID врача изменять нельзя"
        );
    }

    auto it = std::find_if(
        doctors.begin(),
        doctors.end(),
        [id](const Doctor& item) {
            return item.getId() == id;
        }
    );

    if (it == doctors.end()) {
        throw NotFoundException(
            "Врач не найден"
        );
    }

    if (!doctor.getBirthDate().isValid()) {
        throw ValidationException(
            "Некорректная дата рождения врача"
        );
    }

    const Doctor previous = *it;
    *it = doctor;

    try {
        saveDoctors();
    }
    catch (...) {
        *it = previous;
        throw;
    }
}


void ClinicSystem::deleteDoctor(int id) {
    requireAdministrator();

    auto it = std::find_if(
        doctors.begin(),
        doctors.end(),
        [id](const Doctor& doctor) {
            return doctor.getId() == id;
        }
    );

    if (it == doctors.end()) {
        throw NotFoundException(
            "Врач не найден"
        );
    }

    const bool hasAppointments = std::any_of(
        appointments.begin(),
        appointments.end(),
        [id](const Appointment& appointment) {
            return appointment.getDoctorId() == id;
        }
    );

    if (hasAppointments) {
        throw ConflictException(
            "Нельзя удалить врача с существующими приёмами"
        );
    }

    const bool hasRequests = std::any_of(
        appointmentRequests.begin(),
        appointmentRequests.end(),
        [id](const AppointmentRequest& request) {
            return request.getDoctorId() == id;
        }
    );
    if (hasRequests) {
        throw ConflictException(
            "Нельзя удалить врача со связанными заявками"
        );
    }

    const bool hasAccount = std::any_of(
        users.begin(),
        users.end(),
        [id](const User& user) {
            return user.getRole() == Role::Doctor &&
                   user.getDoctorId() == id;
        }
    );

    if (hasAccount) {
        throw ConflictException(
            "Сначала удалите учётную запись врача"
        );
    }

    const std::size_t position =
        static_cast<std::size_t>(
            std::distance(doctors.begin(), it)
        );

    const Doctor removed = *it;

    doctors.erase(it);

    try {
        saveDoctors();
    }
    catch (...) {
        doctors.insert(
            doctors.begin() + static_cast<std::ptrdiff_t>(position),
            removed
        );
        throw;
    }
}


const Doctor* ClinicSystem::findDoctorById(int id) const {
    const User& user = requireAuthenticatedUser();

    if (user.getRole() == Role::Doctor &&
        user.getDoctorId() != id) {
        throw AccessDeniedException(
            "Врач может просматривать только свою карточку"
        );
    }

    return findDoctorByIdUnchecked(id);
}


std::vector<Doctor> ClinicSystem::searchDoctorsByName(
    const std::string& query
) const {
    requireStaff();

    std::vector<Doctor> result;

    if (query.empty()) {
        return result;
    }

    return searchByName(doctors, query, [](const Doctor& doctor) -> const std::string& {
        return doctor.getFullName();
    });
}



std::vector<Doctor> ClinicSystem::getActiveDoctors() const {
    const User& user = requireAuthenticatedUser();
    if (user.getRole() != Role::Administrator && user.getRole() != Role::Patient)
        throw AccessDeniedException("Просматривать список врачей могут администратор и пациент");

    std::vector<Doctor> result;
    for (const Doctor& doctor : doctors) {
        if (doctor.getEmploymentStatus()) result.push_back(doctor);
    }
    return result;
}

std::vector<Doctor> ClinicSystem::getActiveDoctorsBySpecialization(const std::string& specialization) const {
    requireStaff();
    const std::string query = detail::normalizeCase(specialization);
    std::vector<Doctor> result;
    for (const Doctor& doctor : doctors) {
        if (doctor.getEmploymentStatus() &&
            (query.empty() || detail::normalizeCase(doctor.getSpecialization()).find(query) != std::string::npos))
            result.push_back(doctor);
    }
    return result;
}


void ClinicSystem::sortDoctorsByName() {
    requireStaff();

    std::vector<Doctor> previous = doctors;

    sortItems(doctors, [](const Doctor& left, const Doctor& right) {
        const std::string leftName = detail::normalizeCase(left.getFullName());
        const std::string rightName = detail::normalizeCase(right.getFullName());
        if (leftName == rightName) return left.getId() < right.getId();
        return leftName < rightName;
    });

    try {
        saveDoctors();
    }
    catch (...) {
        doctors.swap(previous);
        throw;
    }
}


} // namespace clinic
