#include "ClinicSystem.h"

#include "../exceptions/AppException.h"
#include "../storage/FileStorage.h"

#include <algorithm>
#include <cstdint>
#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#endif
#include <vector>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <set>
#include <sstream>
#include <tuple>
#include <utility>
#include <iterator>

namespace clinic {
namespace {

// Нормализация ASCII и кириллицы UTF-8 для поиска без учёта регистра.
std::string normalizeCase(const std::string& value) {
    std::string result = value;
    for (std::size_t i = 0; i < result.size(); ++i) {
        const unsigned char first = static_cast<unsigned char>(result[i]);
        if (first >= 'A' && first <= 'Z') {
            result[i] = static_cast<char>(first + ('a' - 'A'));
        } else if (first == 0xD0 && i + 1 < result.size()) {
            const unsigned char second = static_cast<unsigned char>(result[i + 1]);
            if (second >= 0x90 && second <= 0xAF) result[i + 1] = static_cast<char>(second + 0x20);
            else if (second == 0x81) { result[i] = static_cast<char>(0xD1); result[i + 1] = static_cast<char>(0x91); }
        }
    }
    return result;
}

// ============================================================
// ВСПОМОГАТЕЛЬНЫЕ ФУНКЦИИ
// ============================================================

// Сравнение календарных дат без учёта времени.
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


// Проверка диапазона дат.
bool isDateBetween(
    const DateTime& value,
    const DateTime& from,
    const DateTime& to
) {
    return compareDates(value, from) >= 0 &&
           compareDates(value, to) <= 0;
}


// ============================================================
// ХЕШИРОВАНИЕ ПАРОЛЕЙ
// ============================================================

// Хранение паролей: PBKDF2-HMAC-SHA-256 с индивидуальной случайной солью.
constexpr std::uint32_t PASSWORD_KDF_ITERATIONS = 200000;

std::string toHex(const UCHAR* bytes, std::size_t length) {
    std::ostringstream result;
    result << std::hex << std::setfill('0');
    for (std::size_t i = 0; i < length; ++i)
        result << std::setw(2) << static_cast<unsigned int>(bytes[i]);
    return result.str();
}

bool fromHex(const std::string& text, std::vector<UCHAR>& bytes) {
    if (text.empty() || text.size() % 2 != 0) return false;
    bytes.clear(); bytes.reserve(text.size() / 2);
    for (std::size_t i = 0; i < text.size(); i += 2) {
        unsigned int value = 0;
        std::istringstream input(text.substr(i, 2));
        if (!(input >> std::hex >> value) || value > 255) return false;
        bytes.push_back(static_cast<UCHAR>(value));
    }
    return true;
}

bool derivePasswordKey(const std::string& password, const std::vector<UCHAR>& salt,
                       ULONG iterations, std::vector<UCHAR>& key) {
#ifdef _WIN32
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    const NTSTATUS openStatus = BCryptOpenAlgorithmProvider(
        &algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, BCRYPT_ALG_HANDLE_HMAC_FLAG);
    if (openStatus < 0) return false;
    key.assign(32, 0);
    const NTSTATUS status = BCryptDeriveKeyPBKDF2(
        algorithm, reinterpret_cast<PUCHAR>(const_cast<char*>(password.data())),
        static_cast<ULONG>(password.size()), const_cast<PUCHAR>(salt.data()),
        static_cast<ULONG>(salt.size()), iterations, key.data(),
        static_cast<ULONG>(key.size()), 0);
    BCryptCloseAlgorithmProvider(algorithm, 0);
    return status >= 0;
#else
    (void)password; (void)salt; (void)iterations; (void)key;
    return false;
#endif
}

std::string hashPassword(const std::string& password) {
    if (password.empty()) throw ValidationException("Пароль не может быть пустым");
#ifdef _WIN32
    std::vector<UCHAR> salt(16), key;
    if (BCryptGenRandom(nullptr, salt.data(), static_cast<ULONG>(salt.size()),
                        BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0 ||
        !derivePasswordKey(password, salt, PASSWORD_KDF_ITERATIONS, key))
        throw StorageException("Не удалось безопасно обработать пароль");
    return "pbkdf2_sha256$" + std::to_string(PASSWORD_KDF_ITERATIONS) +
           "$" + toHex(salt.data(), salt.size()) + "$" + toHex(key.data(), key.size());
#else
    throw StorageException("Хеширование паролей в этой ОС не настроено");
#endif
}

bool verifyPassword(const std::string& password, const std::string& storedHash) {
    if (password.empty()) return false;
    if (storedHash.rfind("fnv1a64$", 0) == 0) {
        // Поддержка старого формата только для миграции при успешном входе.
        constexpr std::uint64_t OFFSET_BASIS = 14695981039346656037ULL;
        constexpr std::uint64_t FNV_PRIME = 1099511628211ULL;
        std::uint64_t hash = OFFSET_BASIS;
        for (unsigned char symbol : password) { hash ^= symbol; hash *= FNV_PRIME; }
        std::ostringstream legacy;
        legacy << "fnv1a64$" << std::hex << std::setfill('0') << std::setw(16) << hash;
        return legacy.str() == storedHash;
    }
    const std::string prefix = "pbkdf2_sha256$";
    if (storedHash.rfind(prefix, 0) != 0) return false;
    const std::size_t first = storedHash.find('$', prefix.size());
    const std::size_t second = first == std::string::npos ? first : storedHash.find('$', first + 1);
    if (first == std::string::npos || second == std::string::npos) return false;
    ULONG iterations = 0;
    try { iterations = static_cast<ULONG>(std::stoul(storedHash.substr(prefix.size(), first - prefix.size()))); }
    catch (...) { return false; }
    if (iterations < 10000 || iterations > 2000000) return false;
    std::vector<UCHAR> salt, expected, actual;
    if (!fromHex(storedHash.substr(first + 1, second - first - 1), salt) ||
        !fromHex(storedHash.substr(second + 1), expected) || expected.size() != 32 ||
        !derivePasswordKey(password, salt, iterations, actual)) return false;
    unsigned char difference = 0;
    for (std::size_t i = 0; i < expected.size(); ++i) difference |= expected[i] ^ actual[i];
    return difference == 0;
}


// ============================================================
// РАБОТА С ФАЙЛАМИ
// ============================================================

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


const std::string& ClinicSystem::getDataDirectory() const {
    return dataDirectory;
}


// ============================================================
// ВНУТРЕННИЙ ПОИСК
// ============================================================

const User* ClinicSystem::findUserByLoginUnchecked(
    const std::string& login
) const {
    const auto normalize = [](const std::string& value) {
        return normalizeCase(value);
    };
    const std::string normalizedLogin = normalize(login);
    const auto it = std::find_if(
        users.begin(),
        users.end(),
        [&normalize, &normalizedLogin](const User& user) {
            return normalize(user.getLogin()) == normalizedLogin;
        }
    );

    return it == users.end() ? nullptr : &*it;
}


const Patient* ClinicSystem::findPatientByIdUnchecked(
    int id
) const {
    const auto it = std::find_if(
        patients.begin(),
        patients.end(),
        [id](const Patient& patient) {
            return patient.getId() == id;
        }
    );

    return it == patients.end() ? nullptr : &*it;
}


const Doctor* ClinicSystem::findDoctorByIdUnchecked(
    int id
) const {
    const auto it = std::find_if(
        doctors.begin(),
        doctors.end(),
        [id](const Doctor& doctor) {
            return doctor.getId() == id;
        }
    );

    return it == doctors.end() ? nullptr : &*it;
}


const Appointment* ClinicSystem::findAppointmentByIdUnchecked(
    int id
) const {
    const auto it = std::find_if(
        appointments.begin(),
        appointments.end(),
        [id](const Appointment& appointment) {
            return appointment.getId() == id;
        }
    );

    return it == appointments.end() ? nullptr : &*it;
}


// ============================================================
// ПРОВЕРКА ПРАВ
// ============================================================

const User& ClinicSystem::requireAuthenticatedUser() const {
    if (authenticatedLogin.empty()) {
        throw AccessDeniedException(
            "Необходимо авторизоваться"
        );
    }

    const User* user = findUserByLoginUnchecked(
        authenticatedLogin
    );

    if (user == nullptr) {
        throw AccessDeniedException(
            "Учётная запись не найдена"
        );
    }

    return *user;
}


void ClinicSystem::requireAdministrator() const {
    if (requireAuthenticatedUser().getRole() !=
        Role::Administrator) {
        throw AccessDeniedException(
            "Операция доступна только администратору"
        );
    }
}


void ClinicSystem::requireStaff() const {
    if (requireAuthenticatedUser().getRole() != Role::Administrator) {
        throw AccessDeniedException("Операция доступна только администратору");
    }
}


void ClinicSystem::requirePatientAccess(int patientId) const {
    const User& user = requireAuthenticatedUser();

    if (user.getRole() == Role::Administrator) {
        return;
    }
    if (user.getRole() == Role::Patient && user.getPatientId() == patientId) {
        return;
    }

    if (user.getRole() == Role::Doctor) {
        const bool hasAppointment = std::any_of(
            appointments.begin(),
            appointments.end(),
            [&user, patientId](const Appointment& appointment) {
                return appointment.getDoctorId() == user.getDoctorId() &&
                       appointment.getPatientId() == patientId;
            }
        );

        if (hasAppointment) {
            return;
        }
    }

    throw AccessDeniedException(
        "Нет доступа к данным пациента"
    );
}


void ClinicSystem::requireAppointmentAccess(
    const Appointment& appointment
) const {
    const User& user = requireAuthenticatedUser();

    if (user.getRole() == Role::Administrator) {
        return;
    }
    if (user.getRole() == Role::Patient &&
        appointment.getPatientId() == user.getPatientId()) {
        return;
    }

    if (user.getRole() == Role::Doctor &&
        appointment.getDoctorId() == user.getDoctorId()) {
        return;
    }

    throw AccessDeniedException(
        "Нет доступа к записи на приём"
    );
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

bool ClinicSystem::hasPendingAppointmentRequests() const {
    return std::any_of(appointmentRequests.begin(), appointmentRequests.end(),
        [](const AppointmentRequest& request) { return request.getStatus() == RequestStatus::Pending; });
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
        std::string normalizedLogin = normalizeCase(user.getLogin());
        if (user.getLogin().empty() ||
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


// ============================================================
// АВТОРИЗАЦИЯ
// ============================================================

bool ClinicSystem::hasUsers() const {
    return !users.empty();
}


bool ClinicSystem::isLoginAvailable(const std::string& login) const {
    return !login.empty() && findUserByLoginUnchecked(login) == nullptr;
}

bool ClinicSystem::isPatientIdAvailable(int patientId) const {
    return patientId > 0 && findPatientByIdUnchecked(patientId) == nullptr;
}

bool ClinicSystem::hasAdministrator() const {
    return std::any_of(
        users.begin(),
        users.end(),
        [](const User& user) {
            return user.getRole() == Role::Administrator;
        }
    );
}


// Первоначальное создание администратора.
void ClinicSystem::createInitialAdministrator(
    const std::string& login,
    const std::string& password
) {
    if (!users.empty()) {
        throw ConflictException(
            "Пользователи уже зарегистрированы"
        );
    }

    if (login.empty() || password.empty()) {
        throw ValidationException(
            "Логин и пароль обязательны"
        );
    }

    User administrator(
        login,
        hashPassword(password),
        Role::Administrator,
        0
    );

    users.push_back(administrator);

    try {
        saveUsers();
    }
    catch (...) {
        users.pop_back();
        throw;
    }
}


// Вход пользователя.
void ClinicSystem::registerPatientAccount(const std::string& login,
                                         const std::string& password,
                                         const Patient& patient) {
    if (login.empty() || password.empty()) throw ValidationException("Логин и пароль обязательны");
    if (findUserByLoginUnchecked(login)) throw ConflictException("Такой логин уже существует");
    if (patient.getId() <= 0 || !patient.getBirthDate().isValid()) throw ValidationException("Некорректные данные пациента");
    if (findPatientByIdUnchecked(patient.getId())) throw ConflictException("Пациент с таким ID уже существует");

    User user(login, hashPassword(password), Role::Patient, 0, patient.getId());
    patients.push_back(patient);
    try {
        savePatients();
    } catch (...) {
        patients.pop_back();
        throw;
    }

    users.push_back(user);
    try {
        saveUsers();
    } catch (...) {
        users.pop_back();
        patients.pop_back();
        try { savePatients(); } catch (...) {}
        throw;
    }
}

const User* ClinicSystem::authenticate(
    const std::string& login,
    const std::string& password
) {
    logout();

    const User* user = findUserByLoginUnchecked(login);

    if (user == nullptr ||
        !verifyPassword(password, user->getPasswordHash())) {
        return nullptr;
    }

    // Проверка активности врача.
    if (user->getRole() == Role::Doctor) {
        const Doctor* doctor =
            findDoctorByIdUnchecked(user->getDoctorId());

        if (doctor == nullptr ||
            !doctor->getEmploymentStatus()) {
            return nullptr;
        }
    }

    authenticatedLogin = user->getLogin();
    if (user->getPasswordHash().rfind("fnv1a64$", 0) == 0) {
        auto it = std::find_if(users.begin(), users.end(), [this](const User& item) {
            return normalizeCase(item.getLogin()) == normalizeCase(authenticatedLogin);
        });
        if (it != users.end()) {
            const std::string legacyHash = it->getPasswordHash();
            it->setPasswordHash(hashPassword(password));
            try { saveUsers(); } catch (...) { it->setPasswordHash(legacyHash); throw; }
        }
    }
    return findUserByLoginUnchecked(authenticatedLogin);
}


const User* ClinicSystem::getAuthenticatedUser() const {
    if (authenticatedLogin.empty()) {
        return nullptr;
    }

    return findUserByLoginUnchecked(authenticatedLogin);
}


bool ClinicSystem::isAuthenticated() const {
    return getAuthenticatedUser() != nullptr;
}


void ClinicSystem::logout() {
    authenticatedLogin.clear();
}


// ============================================================
// ПОЛЬЗОВАТЕЛИ
// ============================================================

void ClinicSystem::registerUser(
    const std::string& login,
    const std::string& password,
    Role role,
    int doctorId
) {
    requireAdministrator();

    if (login.empty() || password.empty()) {
        throw ValidationException(
            "Логин и пароль обязательны"
        );
    }

    if (role == Role::Doctor) {
        if (doctorId <= 0) {
            throw ValidationException(
                "Для врача требуется doctorId"
            );
        }

        const Doctor* doctor =
            findDoctorByIdUnchecked(doctorId);

        if (doctor == nullptr) {
            throw NotFoundException(
                "Врач не найден"
            );
        }

        if (!doctor->getEmploymentStatus()) {
            throw ConflictException(
                "Нельзя создать учётную запись неработающему врачу"
            );
        }
    }
    else if (role == Role::Administrator) {
        if (doctorId != 0) {
            throw ValidationException("Для администратора doctorId должен быть 0");
        }
    }
    else {
        throw ValidationException("Роль пациента назначается при регистрации пациента");
    }

    if (findUserByLoginUnchecked(login) != nullptr) {
        throw ConflictException(
            "Такой логин уже существует"
        );
    }

    if (role == Role::Doctor) {
        const bool accountExists = std::any_of(
            users.begin(),
            users.end(),
            [doctorId](const User& user) {
                return user.getRole() == Role::Doctor &&
                       user.getDoctorId() == doctorId;
            }
        );

        if (accountExists) {
            throw ConflictException(
                "У врача уже есть учётная запись"
            );
        }
    }

    User user(
        login,
        hashPassword(password),
        role,
        doctorId
    );

    addUser(user);
}


// Внутреннее добавление учётной записи.
void ClinicSystem::addUser(const User& user) {
    requireAdministrator();

    users.push_back(user);

    try {
        saveUsers();
    }
    catch (...) {
        users.pop_back();
        throw;
    }
}


void ClinicSystem::deleteUser(const std::string& login) {
    requireAdministrator();

    if (login == authenticatedLogin) {
        throw ConflictException(
            "Нельзя удалить текущую учётную запись"
        );
    }

    auto it = std::find_if(
        users.begin(),
        users.end(),
        [&login](const User& user) {
            return user.getLogin() == login;
        }
    );

    if (it == users.end()) {
        throw NotFoundException(
            "Пользователь не найден"
        );
    }

    if (it->getRole() == Role::Administrator) {
        const auto count = std::count_if(
            users.begin(),
            users.end(),
            [](const User& user) {
                return user.getRole() == Role::Administrator;
            }
        );

        if (count <= 1) {
            throw ConflictException(
                "Нельзя удалить последнего администратора"
            );
        }
    }

    const std::size_t position =
        static_cast<std::size_t>(
            std::distance(users.begin(), it)
        );

    const User removed = *it;

    users.erase(it);

    try {
        saveUsers();
    }
    catch (...) {
        users.insert(
            users.begin() + static_cast<std::ptrdiff_t>(position),
            removed
        );
        throw;
    }
}


const User* ClinicSystem::findUserByLogin(
    const std::string& login
) const {
    requireAdministrator();

    return findUserByLoginUnchecked(login);
}


void ClinicSystem::changeOwnPassword(
    const std::string& currentPassword,
    const std::string& newPassword
) {
    const User& currentUser = requireAuthenticatedUser();

    if (!verifyPassword(
            currentPassword,
            currentUser.getPasswordHash())) {
        throw AccessDeniedException(
            "Текущий пароль указан неправильно"
        );
    }

    if (newPassword.empty()) {
        throw ValidationException(
            "Новый пароль не может быть пустым"
        );
    }

    auto it = std::find_if(
        users.begin(),
        users.end(),
        [this](const User& user) {
            return user.getLogin() == authenticatedLogin;
        }
    );

    if (it == users.end()) {
        throw NotFoundException(
            "Учётная запись не найдена"
        );
    }

    const std::string previousHash = it->getPasswordHash();

    it->setPasswordHash(hashPassword(newPassword));

    try {
        saveUsers();
    }
    catch (...) {
        it->setPasswordHash(previousHash);
        throw;
    }
}


void ClinicSystem::resetUserPassword(
    const std::string& login,
    const std::string& newPassword
) {
    requireAdministrator();

    if (newPassword.empty()) {
        throw ValidationException(
            "Новый пароль не может быть пустым"
        );
    }

    auto it = std::find_if(
        users.begin(),
        users.end(),
        [&login](const User& user) {
            return user.getLogin() == login;
        }
    );

    if (it == users.end()) {
        throw NotFoundException(
            "Пользователь не найден"
        );
    }

    const std::string previousHash = it->getPasswordHash();

    it->setPasswordHash(hashPassword(newPassword));

    try {
        saveUsers();
    }
    catch (...) {
        it->setPasswordHash(previousHash);
        throw;
    }
}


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


// Пациенты, доступные текущему пользователю.
std::vector<Patient> ClinicSystem::getPatientsForCurrentUser() const {
    const User& user = requireAuthenticatedUser();

    if (user.getRole() != Role::Doctor) {
        return patients;
    }

    std::vector<Patient> result;

    for (const Appointment& appointment : appointments) {
        if (appointment.getDoctorId() != user.getDoctorId()) {
            continue;
        }

        const Patient* patient =
            findPatientByIdUnchecked(appointment.getPatientId());

        if (patient == nullptr) {
            continue;
        }

        const bool alreadyAdded = std::any_of(
            result.begin(),
            result.end(),
            [patient](const Patient& item) {
                return item.getId() == patient->getId();
            }
        );

        if (!alreadyAdded) {
            result.push_back(*patient);
        }
    }

    return result;
}


// Приёмы, доступные текущему пользователю.
std::vector<Appointment>
ClinicSystem::getAppointmentsForCurrentUser() const {
    const User& user = requireAuthenticatedUser();

    if (user.getRole() != Role::Doctor) {
        return appointments;
    }

    return getAppointmentsByDoctor(user.getDoctorId());
}


// Карточка текущего врача.
const Doctor* ClinicSystem::getCurrentDoctor() const {
    const User& user = requireAuthenticatedUser();

    if (user.getRole() != Role::Doctor) {
        throw AccessDeniedException(
            "Текущий пользователь не является врачом"
        );
    }

    return findDoctorByIdUnchecked(user.getDoctorId());
}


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

    const bool hasPendingRequests = std::any_of(appointmentRequests.begin(), appointmentRequests.end(),
        [id](const AppointmentRequest& request) {
            return request.getPatientId() == id && request.getStatus() == RequestStatus::Pending;
        });
    if (hasPendingRequests) {
        throw ConflictException("Нельзя удалить пациента с ожидающими заявками");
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

    const std::vector<Patient> available =
        user.getRole() == Role::Doctor ? getPatientsForCurrentUser()
        : user.getRole() == Role::Patient
            ? (findPatientByIdUnchecked(user.getPatientId()) != nullptr
                ? std::vector<Patient>{*findPatientByIdUnchecked(user.getPatientId())}
                : std::vector<Patient>{})
            : patients;

    for (const Patient& patient : available) {
        if (normalizeCase(patient.getFullName()).find(normalizeCase(query)) != std::string::npos) {
            result.push_back(patient);
        }
    }

    return result;
}


void ClinicSystem::sortPatientsByName() {
    requireStaff();

    std::vector<Patient> previous = patients;

    std::sort(
        patients.begin(),
        patients.end(),
        [](const Patient& left, const Patient& right) {
            const std::string leftName = normalizeCase(left.getFullName());
            const std::string rightName = normalizeCase(right.getFullName());
            if (leftName == rightName) return left.getId() < right.getId();
            return leftName < rightName;
        }
    );

    try {
        savePatients();
    }
    catch (...) {
        patients.swap(previous);
        throw;
    }
}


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

    for (const Doctor& doctor : doctors) {
        if (normalizeCase(doctor.getFullName()).find(normalizeCase(query)) != std::string::npos) {
            result.push_back(doctor);
        }
    }

    return result;
}


std::vector<Doctor> ClinicSystem::getActiveDoctors() const {
    requireStaff();
    std::vector<Doctor> result;
    for (const Doctor& doctor : doctors)
        if (doctor.getEmploymentStatus()) result.push_back(doctor);
    return result;
}

std::vector<Doctor> ClinicSystem::getActiveDoctorsBySpecialization(const std::string& specialization) const {
    requireStaff();
    const std::string query = normalizeCase(specialization);
    std::vector<Doctor> result;
    for (const Doctor& doctor : doctors) {
        if (doctor.getEmploymentStatus() &&
            (query.empty() || normalizeCase(doctor.getSpecialization()).find(query) != std::string::npos))
            result.push_back(doctor);
    }
    return result;
}


void ClinicSystem::sortDoctorsByName() {
    requireStaff();

    std::vector<Doctor> previous = doctors;

    std::sort(
        doctors.begin(),
        doctors.end(),
        [](const Doctor& left, const Doctor& right) {
            const std::string leftName = normalizeCase(left.getFullName());
            const std::string rightName = normalizeCase(right.getFullName());
            if (leftName == rightName) return left.getId() < right.getId();
            return leftName < rightName;
        }
    );

    try {
        saveDoctors();
    }
    catch (...) {
        doctors.swap(previous);
        throw;
    }
}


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
    if (user.getRole() != Role::Administrator &&
        !(user.getRole() == Role::Patient && user.getPatientId() == patientId))
        throw AccessDeniedException("Нет доступа к записям пациента");
    std::vector<Appointment> result;
    for (const auto& appointment : appointments)
        if (appointment.getPatientId() == patientId) result.push_back(appointment);
    return result;
}

void ClinicSystem::createAppointmentRequest(int requestId, int patientId, int doctorId, const DateTime& dateTime) {
    const User& user = requireAuthenticatedUser();
    if (user.getRole() != Role::Patient || user.getPatientId() != patientId)
        throw AccessDeniedException("Заявку может создать только сам пациент");
    if (requestId <= 0 || !dateTime.isValid()) throw ValidationException("Некорректные данные заявки");
    if (findPatientByIdUnchecked(patientId) == nullptr) throw NotFoundException("Пациент не найден");
    const Doctor* doctor = findDoctorByIdUnchecked(doctorId);
    if (!doctor || !doctor->getEmploymentStatus()) throw NotFoundException("Активный врач не найден");
    if (std::any_of(appointmentRequests.begin(), appointmentRequests.end(), [requestId](const auto& r){ return r.getId() == requestId; }))
        throw ConflictException("Заявка с таким ID уже существует");
    appointmentRequests.emplace_back(requestId, patientId, doctorId, dateTime);
    try { saveAppointmentRequests(); } catch (...) { appointmentRequests.pop_back(); throw; }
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

void ClinicSystem::approveAppointmentRequest(int requestId, int appointmentId) {
    requireAdministrator();
    auto it = std::find_if(appointmentRequests.begin(), appointmentRequests.end(),
        [requestId](const AppointmentRequest& request) { return request.getId() == requestId; });
    if (it == appointmentRequests.end()) throw NotFoundException("Заявка не найдена");
    if (it->getStatus() != RequestStatus::Pending) throw ConflictException("Заявка уже обработана");

    Appointment appointment(appointmentId, it->getPatientId(), it->getDoctorId(), it->getDateTime());
    validateAppointment(appointment);
    if (findAppointmentByIdUnchecked(appointmentId)) throw ConflictException("Приём с таким ID уже существует");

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
        appointments.resize(oldCount);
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


std::vector<Appointment> ClinicSystem::getAppointmentsByDate(
    const DateTime& date
) const {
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

    std::sort(
        appointments.begin(),
        appointments.end(),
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


// ============================================================
// ОТЧЁТЫ
// ============================================================

std::string ClinicSystem::createPatientReport() const {
    requireStaff();

    std::ostringstream report;

    report << "ОТЧЁТ ПО ПАЦИЕНТАМ\n";
    report << "Всего пациентов: " << patients.size() << "\n\n";

    for (const Patient& patient : patients) {
        report << "ID: " << patient.getId() << '\n'
               << "ФИО: " << patient.getFullName() << '\n'
               << "Дата рождения: "
               << patient.getBirthDate().toDateString() << '\n'
               << "Телефон: " << patient.getPhone() << '\n'
               << "Адрес: " << patient.getAddress()
               << "\n\n";
    }

    return report.str();
}


std::string ClinicSystem::createDoctorReport() const {
    requireStaff();

    std::ostringstream report;

    report << "ОТЧЁТ ПО ВРАЧАМ\n";
    report << "Всего врачей: " << doctors.size() << "\n\n";

    for (const Doctor& doctor : doctors) {
        report << "ID: " << doctor.getId() << '\n'
               << "ФИО: " << doctor.getFullName() << '\n'
               << "Телефон: " << doctor.getPhone() << '\n'
               << "Статус: "
               << (doctor.getEmploymentStatus()
                   ? "работает" : "не работает") << '\n'
               << "Квалификация: " << doctor.getQualification() << '\n'
               << "Специализация: " << doctor.getSpecialization()
               << "\n\n";
    }

    return report.str();
}


std::string ClinicSystem::createAppointmentReport(
    const DateTime& date
) const {
    requireStaff();

    std::ostringstream report;

    const auto dailyAppointments = getAppointmentsByDate(date);

    report << "ОТЧЁТ ПО ПРИЁМАМ ЗА "
           << date.toDateString() << '\n';

    report << "Количество приёмов: "
           << dailyAppointments.size() << "\n\n";

    for (const Appointment& appointment : dailyAppointments) {
        const Patient* patient =
            findPatientByIdUnchecked(appointment.getPatientId());

        const Doctor* doctor =
            findDoctorByIdUnchecked(appointment.getDoctorId());

        report << "Приём №" << appointment.getId() << '\n';

        report << "Время: "
               << appointment.getDateTime().toDateTimeString() << '\n';

        report << "Пациент: "
               << (patient != nullptr
                   ? patient->getFullName() : "не найден") << '\n';

        report << "Врач: "
               << (doctor != nullptr
                   ? doctor->getFullName() : "не найден")
               << "\n\n";
    }

    return report.str();
}


std::string ClinicSystem::createDoctorLoadReport(
    const DateTime& from,
    const DateTime& to
) const {
    requireStaff();

    if (!from.isValid() || !to.isValid()) {
        throw ValidationException(
            "Некорректные даты отчёта"
        );
    }

    if (compareDates(from, to) > 0) {
        throw ValidationException(
            "Начальная дата позже конечной"
        );
    }

    std::ostringstream report;

    report << "ОТЧЁТ ПО ЗАГРУЗКЕ ВРАЧЕЙ\n"
           << "Период: "
           << from.toDateString()
           << " - "
           << to.toDateString()
           << "\n\n";

    for (const Doctor& doctor : doctors) {
        int appointmentCount = 0;

        for (const Appointment& appointment : appointments) {
            if (appointment.getDoctorId() == doctor.getId() &&
                isDateBetween(
                    appointment.getDateTime(),
                    from,
                    to
                )) {
                ++appointmentCount;
            }
        }

        report << doctor.getFullName()
               << " (" << doctor.getSpecialization() << "): "
               << appointmentCount
               << " приём(ов)\n";
    }

    return report.str();
}

} // namespace clinic