#include "ClinicSystem.h"
#include "StringUtils.h"
#include "../security/PasswordHasher.h"
#include "../exceptions/AppException.h"

#include <algorithm>
#include <cctype>
#include <string>

namespace clinic {
namespace {


template <typename Collection>
const typename Collection::value_type* findById(const Collection& items, int id) {
    const auto it = std::find_if(items.begin(), items.end(), [id](const auto& item) {
        return item.getId() == id;
    });
    return it == items.end() ? nullptr : &*it;
}

} // namespace

// ============================================================
// ВНУТРЕННИЙ ПОИСК
// ============================================================

const User* ClinicSystem::findUserByLoginUnchecked(const std::string& login) const {
    const std::string normalizedLogin = detail::normalizeCase(login);
    const auto it = std::find_if(
        users.begin(),
        users.end(),
        [&normalizedLogin](const User& user) {
            return detail::normalizeCase(user.getLogin()) == normalizedLogin;
        }
    );

    return it == users.end() ? nullptr : &*it;
}


const Patient* ClinicSystem::findPatientByIdUnchecked(int id) const {
    return findById(patients, id);
}


const Doctor* ClinicSystem::findDoctorByIdUnchecked(int id) const {
    return findById(doctors, id);
}

const Appointment* ClinicSystem::findAppointmentByIdUnchecked(int id) const {
    return findById(appointments, id);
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
// АВТОРИЗАЦИЯ
// ============================================================

bool ClinicSystem::hasUsers() const {
    return !users.empty();
}


bool ClinicSystem::isLoginAvailable(const std::string& login) const {
    return detail::isValidLogin(login) && findUserByLoginUnchecked(login) == nullptr;
}

bool ClinicSystem::isPatientIdAvailable(int patientId) const {
    return patientId > 0 && findPatientByIdUnchecked(patientId) == nullptr;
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

    if (!detail::isValidLogin(login)) {
        throw ValidationException("Логин может содержать только английские буквы, цифры, _ и -");
    }
    if (password.empty()) {
        throw ValidationException("Пароль обязателен");
    }

    User administrator(
        login,
        PasswordHasher::hash(password),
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
    if (!detail::isValidLogin(login)) throw ValidationException("Логин может содержать только английские буквы, цифры, _ и -");
    if (password.empty()) throw ValidationException("Пароль обязателен");
    if (findUserByLoginUnchecked(login)) throw ConflictException("Такой логин уже существует");
    if (patient.getId() <= 0 || !patient.getBirthDate().isValid()) throw ValidationException("Некорректные данные пациента");
    if (findPatientByIdUnchecked(patient.getId())) throw ConflictException("Пациент с таким ID уже существует");

    User user(login, PasswordHasher::hash(password), Role::Patient, 0, patient.getId());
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
        !PasswordHasher::verify(password, user->getPasswordHash())) {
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
            return detail::normalizeCase(item.getLogin()) == detail::normalizeCase(authenticatedLogin);
        });
        if (it != users.end()) {
            const std::string legacyHash = it->getPasswordHash();
            it->setPasswordHash(PasswordHasher::hash(password));
            try { saveUsers(); } catch (...) { it->setPasswordHash(legacyHash); throw; }
        }
    }
    return findUserByLoginUnchecked(authenticatedLogin);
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

    if (!detail::isValidLogin(login)) {
        throw ValidationException("Логин может содержать только английские буквы, цифры, _ и -");
    }
    if (password.empty()) {
        throw ValidationException("Пароль обязателен");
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
        PasswordHasher::hash(password),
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

    if (detail::normalizeCase(login) == detail::normalizeCase(authenticatedLogin)) {
        throw ConflictException(
            "Нельзя удалить текущую учётную запись"
        );
    }

    auto it = std::find_if(
        users.begin(),
        users.end(),
        [&login](const User& user) {
            return detail::normalizeCase(user.getLogin()) == detail::normalizeCase(login);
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

    if (!PasswordHasher::verify(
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

    it->setPasswordHash(PasswordHasher::hash(newPassword));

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
            return detail::normalizeCase(user.getLogin()) == detail::normalizeCase(login);
        }
    );

    if (it == users.end()) {
        throw NotFoundException(
            "Пользователь не найден"
        );
    }

    const std::string previousHash = it->getPasswordHash();

    it->setPasswordHash(PasswordHasher::hash(newPassword));

    try {
        saveUsers();
    }
    catch (...) {
        it->setPasswordHash(previousHash);
        throw;
    }
}


} // namespace clinic
