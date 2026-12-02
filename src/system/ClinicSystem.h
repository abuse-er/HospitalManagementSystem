#pragma once

#include "../domain/Person.h"
#include "../domain/User.h"
#include "../domain/Appointment.h"
#include "../domain/AppointmentRequest.h"
#include "../enums/Role.h"

#include <string>
#include <vector>

namespace clinic {

class ClinicSystem {
private:
    std::string dataDirectory;

    std::vector<Patient> patients;
    std::vector<Doctor> doctors;
    std::vector<User> users;
    std::vector<Appointment> appointments;
    std::vector<AppointmentRequest> appointmentRequests;

    std::string authenticatedLogin;

    // Внутренний поиск без проверки прав
    const User* findUserByLoginUnchecked(
        const std::string& login
    ) const;

    const Patient* findPatientByIdUnchecked(int id) const;
    const Doctor* findDoctorByIdUnchecked(int id) const;

    const Appointment* findAppointmentByIdUnchecked(int id) const;

    // Проверка авторизации и прав
    const User& requireAuthenticatedUser() const;

    void requireAdministrator() const;
    void requireStaff() const;

    void requirePatientAccess(int patientId) const;

    void requireAppointmentAccess(
        const Appointment& appointment
    ) const;

    // Внутреннее добавление пользователя
    void addUser(const User& user);

    // Проверка доступности врача
    bool isDoctorAvailable(
        int doctorId,
        const DateTime& dateTime,
        int ignoredAppointmentId = 0
    ) const;

    // Проверка записи на приём
    void validateAppointment(
        const Appointment& appointment,
        int ignoredAppointmentId = 0
    ) const;

    // Сохранение отдельных коллекций
    void savePatients() const;
    void saveDoctors() const;
    void saveUsers() const;
    void saveAppointments() const;
    void saveAppointmentRequests() const;

public:
    explicit ClinicSystem(
        const std::string& dataDirectory = "data"
    );

    // Загрузка и сохранение
    void loadData();
    void saveData() const;
    bool hasPendingAppointmentRequests() const;

    const std::string& getDataDirectory() const;

    // Авторизация
    bool hasUsers() const;
    bool hasAdministrator() const;
    bool isLoginAvailable(const std::string& login) const;
    bool isPatientIdAvailable(int patientId) const;

    void createInitialAdministrator(
        const std::string& login,
        const std::string& password
    );
    void registerPatientAccount(const std::string& login, const std::string& password,
                                const Patient& patient);

    const User* authenticate(
        const std::string& login,
        const std::string& password
    );

    const User* getAuthenticatedUser() const;

    bool isAuthenticated() const;
    void logout();

    // Управление учётными записями
    void registerUser(
        const std::string& login,
        const std::string& password,
        Role role,
        int doctorId = 0
    );

    void deleteUser(const std::string& login);

    const User* findUserByLogin(
        const std::string& login
    ) const;

    void changeOwnPassword(
        const std::string& currentPassword,
        const std::string& newPassword
    );

    void resetUserPassword(
        const std::string& login,
        const std::string& newPassword
    );

    // Получение коллекций
    const std::vector<Patient>& getPatients() const;
    const std::vector<Doctor>& getDoctors() const;
    const std::vector<User>& getUsers() const;
    const std::vector<Appointment>& getAppointments() const;

    std::vector<Patient> getPatientsForCurrentUser() const;
    std::vector<Appointment> getAppointmentsForCurrentUser() const;

    const Doctor* getCurrentDoctor() const;

    // Пациенты
    void addPatient(const Patient& patient);

    void updatePatient(
        int id,
        const Patient& patient
    );

    void deletePatient(int id);

    const Patient* findPatientById(int id) const;

    std::vector<Patient> searchPatientsByName(
        const std::string& query
    ) const;

    void sortPatientsByName();

    // Врачи
    void addDoctor(const Doctor& doctor);

    void updateDoctor(
        int id,
        const Doctor& doctor
    );

    void deleteDoctor(int id);

    const Doctor* findDoctorById(int id) const;

    std::vector<Doctor> searchDoctorsByName(
        const std::string& query
    ) const;

    std::vector<Doctor> getActiveDoctors() const;
    std::vector<Doctor> getActiveDoctorsBySpecialization(const std::string& specialization) const;

    void sortDoctorsByName();

    // Приёмы
    void addAppointment(const Appointment& appointment);

    void updateAppointment(
        int id,
        const Appointment& appointment
    );

    void deleteAppointment(int id);

    const Appointment* findAppointmentById(int id) const;

    std::vector<Appointment> getAppointmentsByDoctor(
        int doctorId
    ) const;
    std::vector<Appointment> getAppointmentsByPatient(int patientId) const;
    void createAppointmentRequest(int requestId, int patientId, int doctorId, const DateTime& dateTime);
    std::vector<AppointmentRequest> getAppointmentRequestsForPatient(int patientId) const;
    std::vector<AppointmentRequest> getPendingAppointmentRequests() const;
    void approveAppointmentRequest(int requestId, int appointmentId);
    void rejectAppointmentRequest(int requestId);

    std::vector<Appointment> getAppointmentsByDate(
        const DateTime& date
    ) const;

    void sortAppointmentsByDateTime();

    // Отчёты
    std::string createPatientReport() const;

    std::string createDoctorReport() const;

    std::string createAppointmentReport(
        const DateTime& date
    ) const;

    std::string createDoctorLoadReport(
        const DateTime& from,
        const DateTime& to
    ) const;
};

}