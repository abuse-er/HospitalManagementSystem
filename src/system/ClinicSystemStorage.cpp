#include <algorithm>

#include "ClinicSystem.h"
#include "StringUtils.h"
#include "../exceptions/AppException.h"
#include "../storage/FileStorage.h"

#include <filesystem>
#include <fstream>
#include <iomanip>
#include <set>
#include <sstream>
#include <tuple>
#include <vector>

namespace clinic {
namespace {


template <typename Collection>
const typename Collection::value_type* findById(
    const Collection& items,
    int id
) {
    const auto it = std::find_if(items.begin(), items.end(), [id](const auto& item) {
        return item.getId() == id;
    });
    return it == items.end() ? nullptr : &*it;
}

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

int compareDates(const DateTime& left, const DateTime& right) {
    const auto leftDate = std::make_tuple(
        left.getYear(), left.getMonth(), left.getDay()
    );

    const auto rightDate = std::make_tuple(
        right.getYear(), right.getMonth(), right.getDay()
    );

    if (leftDate < rightDate) {
        return -1;
    }

    if (rightDate < leftDate) {
        return 1;
    }

    return 0;
}


std::string makeFilePath(
    const std::string& directory,
    const std::string& fileName
) {
    return (
        std::filesystem::path(directory) / fileName
    ).string();
}


// Создание пустого файла, если он отсутствует.
void ensureFileExists(const std::string& path) {
    if (std::filesystem::exists(path)) {
        return;
    }

    std::ofstream file(path);

    if (!file.is_open()) {
        throw StorageException(
            "Не удалось создать файл: " + path
        );
    }
}


// Преобразование числа в роль.
Role roleFromInt(int value) {
    switch (value) {
        case static_cast<int>(Role::Administrator):
            return Role::Administrator;

        case 1: // Старый формат: роль регистратора заменена ролью администратора.
            return Role::Administrator;

        case static_cast<int>(Role::Doctor):
            return Role::Doctor;

        case static_cast<int>(Role::Patient):
            return Role::Patient;

        default:
            throw StorageException(
                "Неизвестная роль пользователя"
            );
    }
}


// ============================================================
// СЕРИАЛИЗАЦИЯ ПАЦИЕНТОВ
// ============================================================

Patient parsePatient(std::istream& input) {
    int id = 0;
    std::string fullName;
    DateTime birthDate(2000, 1, 1);
    std::string phone;
    std::string address;

    if (!(input >> id
                 >> std::quoted(fullName)
                 >> birthDate
                 >> std::quoted(phone)
                 >> std::quoted(address))) {
        throw StorageException(
            "Ошибка чтения данных пациента"
        );
    }

    return Patient(
        id,
        fullName,
        birthDate,
        phone,
        address
    );
}


void formatPatient(
    std::ostream& output,
    const Patient& patient
) {
    output << patient.getId() << ' '
           << std::quoted(patient.getFullName()) << ' '
           << patient.getBirthDate() << ' '
           << std::quoted(patient.getPhone()) << ' '
           << std::quoted(patient.getAddress());
}


// ============================================================
// СЕРИАЛИЗАЦИЯ ВРАЧЕЙ
// ============================================================

Doctor parseDoctor(std::istream& input) {
    int id = 0;
    std::string fullName;
    DateTime birthDate(2000, 1, 1);
    std::string phone;
    int employmentStatus = 0;
    std::string qualification;
    std::string specialization;

    if (!(input >> id
                 >> std::quoted(fullName)
                 >> birthDate
                 >> std::quoted(phone)
                 >> employmentStatus
                 >> std::quoted(qualification)
                 >> std::quoted(specialization))) {
        throw StorageException(
            "Ошибка чтения данных врача"
        );
    }

    if (employmentStatus != 0 && employmentStatus != 1) {
        throw StorageException(
            "Некорректный статус работы врача"
        );
    }

    return Doctor(
        id,
        fullName,
        birthDate,
        phone,
        employmentStatus == 1,
        qualification,
        specialization
    );
}


void formatDoctor(
    std::ostream& output,
    const Doctor& doctor
) {
    output << doctor.getId() << ' '
           << std::quoted(doctor.getFullName()) << ' '
           << doctor.getBirthDate() << ' '
           << std::quoted(doctor.getPhone()) << ' '
           << (doctor.getEmploymentStatus() ? 1 : 0) << ' '
           << std::quoted(doctor.getQualification()) << ' '
           << std::quoted(doctor.getSpecialization());
}


// ============================================================
// СЕРИАЛИЗАЦИЯ ПОЛЬЗОВАТЕЛЕЙ
// ============================================================

User parseUser(std::istream& input) {
    std::string login;
    std::string passwordHash;
    int roleValue = -1;
    int doctorId = 0;
    int patientId = 0;

    if (!(input >> std::quoted(login)
                 >> std::quoted(passwordHash)
                 >> roleValue
                 >> doctorId)) {
        throw StorageException("Ошибка чтения учётной записи");
    }
    // patientId добавлен в новом формате; старые записи врача/админа его не содержат.
    if (!(input >> patientId)) {
        input.clear();
        patientId = 0;
    }

    return User(
        login,
        passwordHash,
        roleFromInt(roleValue),
        doctorId,
        patientId
    );
}


void formatUser(
    std::ostream& output,
    const User& user
) {
    output << std::quoted(user.getLogin()) << ' '
           << std::quoted(user.getPasswordHash()) << ' '
           << static_cast<int>(user.getRole()) << ' '
           << user.getDoctorId() << ' '
           << user.getPatientId();
}


// ============================================================
// СЕРИАЛИЗАЦИЯ ПРИЁМОВ
// ============================================================

Appointment parseAppointment(std::istream& input) {
    int id = 0;
    int patientId = 0;
    int doctorId = 0;
    DateTime dateTime(2000, 1, 1);

    if (!(input >> id
                 >> patientId
                 >> doctorId
                 >> dateTime)) {
        throw StorageException(
            "Ошибка чтения записи на приём"
        );
    }

    return Appointment(
        id,
        patientId,
        doctorId,
        dateTime
    );
}


void formatAppointment(
    std::ostream& output,
    const Appointment& appointment
) {
    output << appointment.getId() << ' '
           << appointment.getPatientId() << ' '
           << appointment.getDoctorId() << ' '
           << appointment.getDateTime();
}

} // namespace

// ============================================================
// КОНСТРУКТОР
// ============================================================

ClinicSystem::ClinicSystem(const std::string& dataDirectory)
    : dataDirectory(dataDirectory) {

    if (this->dataDirectory.empty()) {
        throw StorageException(
            "Путь к папке данных пуст"
        );
    }

    std::error_code error;

    std::filesystem::create_directories(
        this->dataDirectory,
        error
    );

    if (error) {
        throw StorageException(
            "Не удалось создать папку данных"
        );
    }

    loadData();
}


// ============================================================
// СОХРАНЕНИЕ ДАННЫХ
// ============================================================

void ClinicSystem::savePatients() const {
    FileStorage<Patient> storage(
        makeFilePath(dataDirectory, "patients.txt")
    );

    storage.save(patients, formatPatient);
}


void ClinicSystem::saveDoctors() const {
    FileStorage<Doctor> storage(
        makeFilePath(dataDirectory, "doctors.txt")
    );

    storage.save(doctors, formatDoctor);
}


void ClinicSystem::saveUsers() const {
    FileStorage<User> storage(
        makeFilePath(dataDirectory, "users.txt")
    );

    storage.save(users, formatUser);
}


void ClinicSystem::saveAppointments() const {
    FileStorage<Appointment> storage(makeFilePath(dataDirectory, "appointments.txt"));
    storage.save(appointments, formatAppointment);
}

void ClinicSystem::saveAppointmentRequests() const {
    FileStorage<AppointmentRequest> storage(makeFilePath(dataDirectory, "appointment_requests.txt"));
    storage.save(appointmentRequests, [](std::ostream& out, const AppointmentRequest& request) {
        out << request.getId() << ' ' << request.getPatientId() << ' ' << request.getDoctorId() << ' '
            << request.getDateTime() << ' ' << static_cast<int>(request.getStatus());
    });
}

void ClinicSystem::saveData() const {
    savePatients(); saveDoctors(); saveUsers(); saveAppointments(); saveAppointmentRequests();
}

// ============================================================
// ЗАГРУЗКА ДАННЫХ
// ============================================================

void ClinicSystem::loadData() {
    const std::string patientsPath =
        makeFilePath(dataDirectory, "patients.txt");

    const std::string doctorsPath =
        makeFilePath(dataDirectory, "doctors.txt");

    const std::string usersPath =
        makeFilePath(dataDirectory, "users.txt");

    const std::string appointmentsPath =
        makeFilePath(dataDirectory, "appointments.txt");
    const std::string requestsPath = makeFilePath(dataDirectory, "appointment_requests.txt");

    ensureFileExists(patientsPath);
    ensureFileExists(doctorsPath);
    ensureFileExists(usersPath);
    ensureFileExists(appointmentsPath);
    ensureFileExists(requestsPath);

    FileStorage<Patient> patientStorage(patientsPath);
    FileStorage<Doctor> doctorStorage(doctorsPath);
    FileStorage<User> userStorage(usersPath);
    FileStorage<Appointment> appointmentStorage(appointmentsPath);
    FileStorage<AppointmentRequest> requestStorage(requestsPath);

    std::vector<Patient> loadedPatients =
        patientStorage.load(parsePatient);

    std::vector<Doctor> loadedDoctors =
        doctorStorage.load(parseDoctor);

    std::vector<User> loadedUsers =
        userStorage.load(parseUser);

    std::vector<Appointment> loadedAppointments =
        appointmentStorage.load(parseAppointment);
    std::vector<AppointmentRequest> loadedRequests = requestStorage.load([](std::istream& in) {
        int id = 0, patientId = 0, doctorId = 0, status = 0;
        DateTime dateTime(2000, 1, 1);
        if (!(in >> id >> patientId >> doctorId >> dateTime >> status) || status < 0 || status > 2)
            throw StorageException("Некорректная заявка на приём");
        return AppointmentRequest(id, patientId, doctorId, dateTime, static_cast<RequestStatus>(status));
    });


    // Проверка ID пациентов.
    std::set<int> patientIds;

    for (const Patient& patient : loadedPatients) {
        if (patient.getId() <= 0 ||
            !patientIds.insert(patient.getId()).second) {
            throw StorageException(
                "Некорректный или повторяющийся ID пациента"
            );
        }
    }


    // Проверка ID врачей.
    std::set<int> doctorIds;

    for (const Doctor& doctor : loadedDoctors) {
        if (doctor.getId() <= 0 ||
            !doctorIds.insert(doctor.getId()).second) {
            throw StorageException(
                "Некорректный или повторяющийся ID врача"
            );
        }
    }


    // Проверка учётных записей.
    std::set<std::string> logins;
    std::set<int> doctorsWithAccounts;

    for (const User& user : loadedUsers) {
        std::string normalizedLogin = detail::normalizeCase(user.getLogin());
        if (!detail::isValidLogin(user.getLogin()) ||
            !logins.insert(normalizedLogin).second) {
            throw StorageException(
                "Некорректный или повторяющийся логин"
            );
        }

        if (user.getRole() == Role::Doctor) {
            if (user.getDoctorId() <= 0 ||
                doctorIds.find(user.getDoctorId()) == doctorIds.end()) {
                throw StorageException(
                    "Учётная запись связана с несуществующим врачом"
                );
            }
            if (!doctorsWithAccounts.insert(user.getDoctorId()).second) {
                throw StorageException("У врача несколько учётных записей");
            }
            if (user.getPatientId() != 0) {
                throw StorageException("У врача не должно быть patientId");
            }
        }
        else if (user.getRole() == Role::Patient) {
            if (user.getPatientId() <= 0 ||
                patientIds.find(user.getPatientId()) == patientIds.end()) {
                throw StorageException("Учётная запись связана с несуществующим пациентом");
            }
            if (user.getDoctorId() != 0) {
                throw StorageException("У пациента не должно быть doctorId");
            }
        }
        else if (user.getDoctorId() != 0 || user.getPatientId() != 0) {
            throw StorageException("У администратора обнаружена неверная связь с пациентом или врачом");
        }
    }


    // Проверка приёмов.
    std::set<int> appointmentIds;

    std::set<std::tuple<int, int, int, int, int, int>> doctorSlots;
    std::set<std::tuple<int, int, int, int, int, int>> patientSlots;

    for (const Appointment& appointment : loadedAppointments) {
        if (appointment.getId() <= 0 ||
            !appointmentIds.insert(appointment.getId()).second) {
            throw StorageException(
                "Некорректный или повторяющийся ID приёма"
            );
        }

        if (patientIds.find(appointment.getPatientId()) ==
            patientIds.end()) {
            throw StorageException(
                "Приём ссылается на несуществующего пациента"
            );
        }

        if (doctorIds.find(appointment.getDoctorId()) ==
            doctorIds.end()) {
            throw StorageException(
                "Приём ссылается на несуществующего врача"
            );
        }

        const DateTime& dateTime = appointment.getDateTime();

        if (!dateTime.isValid()) {
            throw StorageException(
                "Обнаружена некорректная дата приёма"
            );
        }

        const auto doctorSlot = std::make_tuple(
            appointment.getDoctorId(),
            dateTime.getYear(),
            dateTime.getMonth(),
            dateTime.getDay(),
            dateTime.getHour(),
            dateTime.getMinute()
        );

        if (!doctorSlots.insert(doctorSlot).second) {
            throw StorageException(
                "У врача две записи на одно время"
            );
        }

        const auto patientSlot = std::make_tuple(
            appointment.getPatientId(),
            dateTime.getYear(),
            dateTime.getMonth(),
            dateTime.getDay(),
            dateTime.getHour(),
            dateTime.getMinute()
        );

        if (!patientSlots.insert(patientSlot).second) {
            throw StorageException(
                "У пациента две записи на одно время"
            );
        }
    }

    patients.swap(loadedPatients);
    doctors.swap(loadedDoctors);
    users.swap(loadedUsers);
    appointments.swap(loadedAppointments);

    std::set<int> requestIds;
    for (const AppointmentRequest& request : loadedRequests) {
        if (request.getId() <= 0 || !requestIds.insert(request.getId()).second)
            throw StorageException("Некорректный или повторяющийся ID заявки");
        if (patientIds.find(request.getPatientId()) == patientIds.end())
            throw StorageException("Заявка связана с несуществующим пациентом");
        if (doctorIds.find(request.getDoctorId()) == doctorIds.end())
            throw StorageException("Заявка связана с несуществующим врачом");
        if (!request.getDateTime().isValid())
            throw StorageException("В заявке указана некорректная дата");
    }

    appointmentRequests.swap(loadedRequests);
}



} // namespace clinic
