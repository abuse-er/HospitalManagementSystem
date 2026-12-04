#include "ClinicSystem.h"
#include "ClinicReport.h"
#include "../exceptions/AppException.h"

#include <algorithm>
#include <iomanip>
#include <limits>
#include <tuple>
#include <utility>
#include <vector>

namespace clinic {
namespace {

int compareDates(const DateTime& left, const DateTime& right) {
    const auto leftDate = std::make_tuple(
        left.getYear(), left.getMonth(), left.getDay()
    );
    const auto rightDate = std::make_tuple(
        right.getYear(), right.getMonth(), right.getDay()
    );
    if (leftDate < rightDate) return -1;
    if (rightDate < leftDate) return 1;
    return 0;
}

} // namespace

// ============================================================
// ПРИЁМЫ
// ============================================================

bool ClinicSystem::isDoctorAvailable(
    int doctorId,
    const DateTime& dateTime,
    int ignoredAppointmentId
) const {
    return std::none_of(
        appointments.begin(),
        appointments.end(),
        [doctorId, &dateTime, ignoredAppointmentId]
        (const Appointment& appointment) {
            return appointment.getId() != ignoredAppointmentId &&
                   appointment.getDoctorId() == doctorId &&
                   appointment.getDateTime() == dateTime;
        }
    );
}


void ClinicSystem::validateAppointment(
    const Appointment& appointment,
    int ignoredAppointmentId
) const {
    if (appointment.getId() <= 0 ||
        appointment.getPatientId() <= 0 ||
        appointment.getDoctorId() <= 0) {
        throw ValidationException(
            "ID приёма, пациента и врача должны быть положительными"
        );
    }

    if (findPatientByIdUnchecked(
            appointment.getPatientId()) == nullptr) {
        throw NotFoundException(
            "Пациент не найден"
        );
    }

    const Doctor* doctor =
        findDoctorByIdUnchecked(appointment.getDoctorId());

    if (doctor == nullptr) {
        throw NotFoundException(
            "Врач не найден"
        );
    }

    if (!doctor->getEmploymentStatus()) {
        throw ConflictException(
            "Нельзя записать пациента к неработающему врачу"
        );
    }

    if (!appointment.getDateTime().isValid()) {
        throw ValidationException(
            "Некорректная дата или время приёма"
        );
    }

    if (!isDoctorAvailable(
            appointment.getDoctorId(),
            appointment.getDateTime(),
            ignoredAppointmentId)) {
        throw ConflictException(
            "Врач уже занят в это время"
        );
    }

    const bool patientIsBusy = std::any_of(
        appointments.begin(),
        appointments.end(),
        [&appointment, ignoredAppointmentId]
        (const Appointment& existing) {
            return existing.getId() != ignoredAppointmentId &&
                   existing.getPatientId() == appointment.getPatientId() &&
                   existing.getDateTime() == appointment.getDateTime();
        }
    );

    if (patientIsBusy) {
        throw ConflictException(
            "У пациента уже есть приём в это время"
        );
    }
}


std::vector<Appointment> ClinicSystem::getAppointmentsByPatient(int patientId) const {
    const User& user = requireAuthenticatedUser();
    const bool isOwnPatient = user.getRole() == Role::Patient && user.getPatientId() == patientId;
    const bool isAdministrator = user.getRole() == Role::Administrator;
    const bool isTreatingDoctor = user.getRole() == Role::Doctor &&
        std::any_of(appointments.begin(), appointments.end(), [&user, patientId](const Appointment& appointment) {
            return appointment.getDoctorId() == user.getDoctorId() && appointment.getPatientId() == patientId;
        });
    if (!isAdministrator && !isOwnPatient && !isTreatingDoctor)
        throw AccessDeniedException("Нет доступа к записям пациента");

    std::vector<Appointment> result;
    for (const Appointment& appointment : appointments) {
        if (appointment.getPatientId() == patientId &&
            (isAdministrator || isOwnPatient || appointment.getDoctorId() == user.getDoctorId()))
            result.push_back(appointment);
    }
    return result;
}

int ClinicSystem::createAppointmentRequest(int patientId, int doctorId, const DateTime& dateTime) {
    const User& user = requireAuthenticatedUser();
    if (user.getRole() != Role::Patient || user.getPatientId() != patientId)
        throw AccessDeniedException("Заявку может создать только сам пациент");
    if (!dateTime.isValid()) throw ValidationException("Некорректные данные заявки");
    if (findPatientByIdUnchecked(patientId) == nullptr) throw NotFoundException("Пациент не найден");
    const Doctor* doctor = findDoctorByIdUnchecked(doctorId);
    if (!doctor || !doctor->getEmploymentStatus()) throw NotFoundException("Активный врач не найден");

    const bool slotIsOccupied = std::any_of(
        appointments.begin(), appointments.end(),
        [patientId, doctorId, &dateTime](const Appointment& appointment) {
            return appointment.getDateTime() == dateTime &&
                   (appointment.getDoctorId() == doctorId || appointment.getPatientId() == patientId);
        }
    );
    if (slotIsOccupied) throw ConflictException("Врач или пациент уже занят в это время");

    const bool duplicatePendingRequest = std::any_of(
        appointmentRequests.begin(), appointmentRequests.end(),
        [patientId, doctorId, &dateTime](const AppointmentRequest& request) {
            return request.getStatus() == RequestStatus::Pending &&
                   request.getPatientId() == patientId && request.getDoctorId() == doctorId &&
                   request.getDateTime() == dateTime;
        }
    );
    if (duplicatePendingRequest) throw ConflictException("Такая заявка уже ожидает подтверждения");

    int requestId = 1;
    for (const AppointmentRequest& request : appointmentRequests) {
        if (request.getId() >= requestId) {
            if (request.getId() == std::numeric_limits<int>::max())
                throw ConflictException("Достигнут предел количества заявок");
            requestId = request.getId() + 1;
        }
    }

    appointmentRequests.emplace_back(requestId, patientId, doctorId, dateTime);
    try { saveAppointmentRequests(); } catch (...) { appointmentRequests.pop_back(); throw; }
    return requestId;
}

std::vector<AppointmentRequest> ClinicSystem::getAppointmentRequestsForPatient(int patientId) const {
    const User& user = requireAuthenticatedUser();
    if (user.getRole() != Role::Administrator && !(user.getRole() == Role::Patient && user.getPatientId() == patientId))
        throw AccessDeniedException("Нет доступа к заявкам пациента");
    std::vector<AppointmentRequest> result;
    for (const auto& request : appointmentRequests) if (request.getPatientId() == patientId) result.push_back(request);
    return result;
}

std::vector<AppointmentRequest> ClinicSystem::getPendingAppointmentRequests() const {
    requireAdministrator();
    std::vector<AppointmentRequest> result;
    for (const auto& request : appointmentRequests) if (request.getStatus() == RequestStatus::Pending) result.push_back(request);
    return result;
}

void ClinicSystem::approveAppointmentRequest(int requestId) {
    requireAdministrator();
    auto it = std::find_if(appointmentRequests.begin(), appointmentRequests.end(),
        [requestId](const AppointmentRequest& request) { return request.getId() == requestId; });
    if (it == appointmentRequests.end()) throw NotFoundException("Заявка не найдена");
    if (it->getStatus() != RequestStatus::Pending) throw ConflictException("Заявка уже обработана");

    int appointmentId = 1;
    for (const Appointment& existing : appointments) {
        if (existing.getId() >= appointmentId) {
            if (existing.getId() == std::numeric_limits<int>::max())
                throw ConflictException("Достигнут предел количества приёмов");
            appointmentId = existing.getId() + 1;
        }
    }

    Appointment appointment(appointmentId, it->getPatientId(), it->getDoctorId(), it->getDateTime());
    validateAppointment(appointment);

    const std::size_t oldCount = appointments.size();
    appointments.push_back(appointment);
    try {
        saveAppointments();
    } catch (...) {
        appointments.pop_back();
        throw;
    }

    it->setStatus(RequestStatus::Approved);
    try {
        saveAppointmentRequests();
    } catch (...) {
        it->setStatus(RequestStatus::Pending);
        appointments.erase(appointments.begin() + static_cast<std::ptrdiff_t>(oldCount), appointments.end());
        try { saveAppointments(); } catch (...) {}
        throw;
    }
}

void ClinicSystem::rejectAppointmentRequest(int requestId) {
    requireAdministrator();
    auto it = std::find_if(appointmentRequests.begin(), appointmentRequests.end(), [requestId](const auto& r){ return r.getId() == requestId; });
    if (it == appointmentRequests.end()) throw NotFoundException("Заявка не найдена");
    if (it->getStatus() != RequestStatus::Pending) throw ConflictException("Заявка уже обработана");
    it->setStatus(RequestStatus::Rejected);
    try { saveAppointmentRequests(); } catch (...) { it->setStatus(RequestStatus::Pending); throw; }
}

void ClinicSystem::addAppointment(
    const Appointment& appointment
) {
    requireStaff();

    if (findAppointmentByIdUnchecked(appointment.getId()) != nullptr) {
        throw ConflictException(
            "Приём с таким ID уже существует"
        );
    }

    validateAppointment(appointment);

    appointments.push_back(appointment);

    try {
        saveAppointments();
    }
    catch (...) {
        appointments.pop_back();
        throw;
    }
}


void ClinicSystem::updateAppointment(
    int id,
    const Appointment& appointment
) {
    requireStaff();

    if (appointment.getId() != id) {
        throw ValidationException(
            "ID приёма изменять нельзя"
        );
    }

    auto it = std::find_if(
        appointments.begin(),
        appointments.end(),
        [id](const Appointment& item) {
            return item.getId() == id;
        }
    );

    if (it == appointments.end()) {
        throw NotFoundException(
            "Приём не найден"
        );
    }

    validateAppointment(appointment, id);

    const Appointment previous = *it;

    *it = appointment;

    try {
        saveAppointments();
    }
    catch (...) {
        *it = previous;
        throw;
    }
}


void ClinicSystem::deleteAppointment(int id) {
    requireStaff();

    auto it = std::find_if(
        appointments.begin(),
        appointments.end(),
        [id](const Appointment& appointment) {
            return appointment.getId() == id;
        }
    );

    if (it == appointments.end()) {
        throw NotFoundException(
            "Приём не найден"
        );
    }

    const std::size_t position =
        static_cast<std::size_t>(
            std::distance(appointments.begin(), it)
        );

    const Appointment removed = *it;

    appointments.erase(it);

    try {
        saveAppointments();
    }
    catch (...) {
        appointments.insert(
            appointments.begin() + static_cast<std::ptrdiff_t>(position),
            removed
        );
        throw;
    }
}


const Appointment* ClinicSystem::findAppointmentById(int id) const {
    const Appointment* appointment =
        findAppointmentByIdUnchecked(id);

    if (appointment == nullptr) {
        return nullptr;
    }

    requireAppointmentAccess(*appointment);

    return appointment;
}


void ClinicSystem::printAppointment(std::ostream& output,
                                    const Appointment& appointment) const {
    const Appointment* storedAppointment = findAppointmentByIdUnchecked(appointment.getId());
    if (storedAppointment == nullptr) {
        throw NotFoundException("Приём не найден");
    }
    requireAppointmentAccess(*storedAppointment);

    const Patient* patient = findPatientByIdUnchecked(storedAppointment->getPatientId());
    const Doctor* doctor = findDoctorByIdUnchecked(storedAppointment->getDoctorId());

    output << std::left << std::setw(5) << storedAppointment->getId() << " | "
           << std::setw(22) << (patient != nullptr ? patient->getFullName() : "не найден") << " | "
           << std::setw(22) << (doctor != nullptr ? doctor->getFullName() : "не найден") << " | "
           << storedAppointment->getDateTime().toDateTimeString() << '\n';
}


std::vector<Appointment> ClinicSystem::getAppointmentsByDoctor(
    int doctorId
) const {
    const User& user = requireAuthenticatedUser();

    if (user.getRole() == Role::Doctor) {
        if (user.getDoctorId() != doctorId) {
            throw AccessDeniedException(
                "Врач может просматривать только свои приёмы"
            );
        }
    }
    else if (user.getRole() != Role::Administrator) {
        throw AccessDeniedException("Недостаточно прав");
    }

    std::vector<Appointment> result;

    for (const Appointment& appointment : appointments) {
        if (appointment.getDoctorId() == doctorId) {
            result.push_back(appointment);
        }
    }

    return result;
}


std::vector<Appointment> ClinicSystem::getAppointmentsByDate(const DateTime& date) const {
    requireStaff();

    std::vector<Appointment> result;

    for (const Appointment& appointment : appointments) {
        if (compareDates(appointment.getDateTime(), date) == 0) {
            result.push_back(appointment);
        }
    }

    return result;
}


void ClinicSystem::sortAppointmentsByDateTime() {
    requireStaff();

    std::vector<Appointment> previous = appointments;

    std::sort( appointments.begin(), appointments.end(),
        [](const Appointment& left, const Appointment& right) {
            if (left.getDateTime() == right.getDateTime()) {
                return left.getId() < right.getId();
            }

            return left.getDateTime() < right.getDateTime();
        }
    );

    try {
        saveAppointments();
    }
    catch (...) {
        appointments.swap(previous);
        throw;
    }
}


} // namespace clinic
