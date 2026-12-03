#include "Menu.h"

#include "../system/ClinicSystem.h"
#include "../domain/Person.h"
#include "../domain/Appointment.h"
#include "../domain/User.h"
#include "../domain/DateTime.h"
#include "../factories/PersonFactory.h"
#include "../enums/Role.h"
#include "../exceptions/AppException.h"

#include <algorithm>
#include <iostream>
#include <limits>
#include <sstream>
#include <string>
#include <vector>
#ifdef _WIN32
#include <conio.h>
#else
#include <termios.h>
#include <unistd.h>
#endif

namespace clinic {
namespace {

struct InputClosed {};

std::string readLine(const std::string& prompt) {
    std::cout << prompt;

    std::string value;
    if (!std::getline(std::cin, value)) {
        throw InputClosed{};
    }

    return value;
}

std::string readMaskedLine(const std::string& prompt) {
    std::cout << prompt << std::flush;
    std::string value;
#ifdef _WIN32
    for (;;) {
        const int ch = _getch();
        if (ch == '\r' || ch == '\n') break;
        if (ch == '\b') {
            if (!value.empty()) { value.pop_back(); std::cout << "\b \b"; }
            continue;
        }
        if (ch == 0 || ch == 224) { (void)_getch(); continue; }
        value.push_back(static_cast<char>(ch)); std::cout << '*';
    }
#else
    termios oldState{}, newState{};
    if (tcgetattr(STDIN_FILENO, &oldState) == 0) {
        newState = oldState; newState.c_lflag &= static_cast<tcflag_t>(~ECHO);
        tcsetattr(STDIN_FILENO, TCSANOW, &newState);
        std::getline(std::cin, value);
        tcsetattr(STDIN_FILENO, TCSANOW, &oldState);
        for (std::size_t i = 0; i < value.size(); ++i) std::cout << '*';
    } else std::getline(std::cin, value);
#endif
    std::cout << '\n';
    return value;
}

std::string readConfirmedPassword(const std::string& label) {
    for (;;) {
        const std::string password = readMaskedLine("Пароль " + label + ": ");
        if (password.empty()) { std::cout << "Ошибка: пароль не может быть пустым.\n"; continue; }
        if (password != readMaskedLine("Повторите пароль: ")) {
            std::cout << "Ошибка: пароли не совпадают. Повторите ввод.\n"; continue;
        }
        return password;
    }
}

int readPositiveId(const std::string& prompt);

std::string readRequiredLine(const std::string& prompt) {
    std::string value = readLine(prompt);
    if (value.empty()) {
        throw ValidationException("Поле не должно быть пустым");
    }
    return value;
}

int readInt(const std::string& prompt) {
    const std::string line = readLine(prompt);
    std::istringstream input(line);

    int value = 0;
    if (!(input >> value)) {
        throw ValidationException("Необходимо ввести целое число");
    }

    input >> std::ws;
    if (!input.eof()) {
        throw ValidationException("После числа обнаружены лишние символы");
    }

    return value;
}

bool readBool(const std::string& prompt) {
    while (true) {
        const int value = readInt(prompt + " (1 — да, 0 — нет): ");
        if (value == 0) {
            return false;
        }
        if (value == 1) {
            return true;
        }
        std::cout << "Введите 1 или 0.\n";
    }
}

DateTime readDate(const std::string& prompt) {
    const std::string value = readRequiredLine(prompt + " (ГГГГ-ММ-ДД): ");
    std::istringstream input(value + " 00:00");

    DateTime result(2000, 1, 1);
    if (!(input >> result)) {
        throw ValidationException("Некорректная дата. Используйте формат ГГГГ-ММ-ДД");
    }

    input >> std::ws;
    if (!input.eof()) {
        throw ValidationException("В дате присутствуют лишние символы");
    }

    return result;
}

DateTime readDateTime(const std::string& prompt) {
    const std::string value = readRequiredLine(
        prompt + " (ГГГГ-ММ-ДД ЧЧ:ММ): "
    );
    std::istringstream input(value);

    DateTime result(2000, 1, 1);
    if (!(input >> result)) {
        throw ValidationException(
            "Некорректная дата или время. Используйте формат ГГГГ-ММ-ДД ЧЧ:ММ"
        );
    }

    input >> std::ws;
    if (!input.eof()) {
        throw ValidationException("После даты и времени обнаружены лишние символы");
    }

    return result;
}

void printTableHeader(const std::string& columns) {
    std::cout << columns << '\n';
    for (std::size_t i = 0; i < columns.size(); ++i) std::cout << '-';
    std::cout << '\n';
}

void printAppointmentTableHeader() {
    printTableHeader("ID    | Пациент                | Врач                   | Дата и время");
}

void printPatientTableHeader() {
    printTableHeader("ID    | ФИО                        | Дата рождения | Телефон          | Адрес");
}

void printDoctorTableHeader() {
    printTableHeader("ID    | ФИО                        | Дата рождения | Телефон          | Статус         | Квалификация         | Специализация");
}

void printRequestTableHeader() {
    printTableHeader("ID    | ID пациента | ID врача   | Дата и время     | Статус");
}

int readPositiveId(const std::string& prompt) {
    const int id = readInt(prompt);
    if (id <= 0) {
        throw ValidationException("Идентификатор должен быть положительным");
    }
    return id;
}

const char* roleToString(Role role) {
    switch (role) {
        case Role::Administrator:
            return "Администратор";
        case Role::Doctor:
            return "Врач";
        case Role::Patient:
            return "Пациент";
    }
    return "Неизвестная роль";
}

template <typename Action>
void executeAction(Action action) {
    try {
        action();
    }
    catch (const AppException& exception) {
        std::cout << "Ошибка: " << exception.what() << '\n';
    }
    catch (const std::exception& exception) {
        std::cout << "Ошибка: " << exception.what() << '\n';
    }
}

} // namespace

Menu::Menu(ClinicSystem& system)
    : system(system) {
}

void Menu::run(const User& authenticatedUser) {
    switch (authenticatedUser.getRole()) {
        case Role::Administrator:
            administratorMenu(authenticatedUser);
            break;
        case Role::Doctor:
            doctorMenu(authenticatedUser);
            break;
        case Role::Patient:
            patientMenu(authenticatedUser);
            break;
        default:
            std::cout << "Неизвестная роль пользователя.\n";
            break;
    }
}

// -------------------- Меню администратора --------------------

void Menu::administratorMenu(const User& user) {
    (void)user;

    while (true) {
        std::cout << "\n========== АДМИНИСТРАТОР =========="
                  << "\n1. Пациенты"
                  << "\n2. Врачи"
                  << "\n3. Записи на приём"
                  << "\n4. Отчёты"
                  << "\n5. Пользователи"
                  << "\n6. Заявки пациентов"
                  << "\n7. Сменить пароль"
                  << "\n0. Выход из учётной записи\n";

        int choice;
        try {
            choice = readInt("Выберите действие: ");
        }
        catch (const InputClosed&) {
            return;
        }
        catch (const std::exception& exception) {
            std::cout << "Ошибка ввода: " << exception.what() << '\n';
            continue;
        }

        try {
            switch (choice) {
                case 1:
                    patientsMenu();
                    break;
                case 2:
                    doctorsMenu(true);
                    break;
                case 3:
                    appointmentsMenu(user, true);
                    break;
                case 4:
                    reportsMenu();
                    break;
                case 5:
                    usersMenu();
                    break;
                case 6: {
                    const auto requests = system.getPendingAppointmentRequests();
                    if (!requests.empty())
                        printRequestTableHeader();
                    for (const auto& request : requests) {
                        std::cout << request << '\n';
                        if (readBool("Подтвердить заявку №" + std::to_string(request.getId()) + "?")) {
                            system.approveAppointmentRequest(request.getId());
                            std::cout << "Заявка подтверждена.\n";
                        } else {
                            system.rejectAppointmentRequest(request.getId());
                            std::cout << "Заявка отклонена.\n";
                        }
                    }
                    if (requests.empty()) std::cout << "Ожидающих заявок нет.\n";
                    break;
                }
                case 7:
                    accountMenu();
                    break;
                case 0:
                    return;
                default:
                    std::cout << "Неизвестный пункт меню.\n";
                    break;
            }
        }
        catch (const InputClosed&) {
            return;
        }
    }
}

// -------------------- Меню пациента --------------------

void Menu::patientMenu(const User& user) {
    while (true) {
        std::cout << "\n========== ЛИЧНЫЙ КАБИНЕТ ПАЦИЕНТА =========="
                  << "\n1. Создать заявку на приём"
                  << "\n2. Мои заявки и записи"
                  << "\n3. Сменить пароль"
                  << "\n0. Выход из учётной записи\n";
        int choice;
        try { choice = readInt("Выберите действие: "); }
        catch (const InputClosed&) { return; }
        catch (const std::exception& exception) {
            std::cout << "Ошибка ввода: " << exception.what() << '\n';
            continue;
        }
        executeAction([&]() {
            if (choice == 0) return;
            if (choice == 1) {
                const std::vector<Doctor> doctors = system.getActiveDoctors();
                if (doctors.empty()) {
                    std::cout << "Нет доступных врачей для записи.\n";
                    return;
                }
                for (std::size_t i = 0; i < doctors.size(); ++i) {
                    std::cout << i + 1 << ". " << doctors[i].getFullName()
                              << " (" << doctors[i].getSpecialization() << ")\n";
                }
                int doctorChoice = readPositiveId("Номер врача из списка: ");
                while (static_cast<std::size_t>(doctorChoice) > doctors.size()) {
                    std::cout << "Выберите номер от 1 до " << doctors.size() << ".\n";
                    doctorChoice = readPositiveId("Номер врача из списка: ");
                }
                const int doctorId = doctors[static_cast<std::size_t>(doctorChoice - 1)].getId();
                const DateTime dateTime = readDateTime("Желаемые дата и время");
                const int requestId = system.createAppointmentRequest(user.getPatientId(), doctorId, dateTime);
                std::cout << "Заявка №" << requestId << " отправлена администратору на подтверждение.\n";
            } else if (choice == 2) {
                const auto requests = system.getAppointmentRequestsForPatient(user.getPatientId());
                if (!requests.empty()) {
                    printRequestTableHeader();
                    for (const AppointmentRequest& request : requests) std::cout << request << '\n';
                }
                const auto appointments = system.getAppointmentsByPatient(user.getPatientId());
                for (const Appointment& appointment : appointments) system.printAppointment(std::cout, appointment);
            } else if (choice == 3) {
                accountMenu();
            } else {
                std::cout << "Неизвестный пункт меню.\n";
            }
        });
        if (choice == 0) return;
    }
}


// -------------------- Меню врача --------------------

void Menu::doctorMenu(const User& user) {
    if (user.getDoctorId() <= 0) {
        std::cout << "У учётной записи врача не указан корректный doctorId.\n";
        return;
    }

    while (true) {
        std::cout << "\n========== ВРАЧ =========="
                  << "\n1. Мои приёмы"
                  << "\n2. Мои пациенты"
                  << "\n3. Сменить пароль"
                  << "\n0. Выход из учётной записи\n";

        int choice;
        try {
            choice = readInt("Выберите действие: ");
        }
        catch (const InputClosed&) {
            return;
        }
        catch (const std::exception& exception) {
            std::cout << "Ошибка ввода: " << exception.what() << '\n';
            continue;
        }

        if (choice == 0) {
            return;
        }

        if (choice == 1) {
            const std::vector<Appointment> appointments =
                system.getAppointmentsByDoctor(user.getDoctorId());

            if (appointments.empty()) {
                std::cout << "У вас пока нет записей на приём.\n";
                continue;
            }

            printAppointmentTableHeader();
            for (const Appointment& appointment : appointments) {
                system.printAppointment(std::cout, appointment);
            }
        }
        else if (choice == 2) {
            const std::vector<Appointment> appointments =
                system.getAppointmentsByDoctor(user.getDoctorId());

            std::vector<int> shownPatientIds;
            for (const Appointment& appointment : appointments) {
                const int patientId = appointment.getPatientId();
                if (std::find(shownPatientIds.begin(), shownPatientIds.end(), patientId)
                    != shownPatientIds.end()) {
                    continue;
                }

                const Patient* patient = system.findPatientById(patientId);
                if (patient != nullptr) {
                    if (shownPatientIds.empty())
                        printPatientTableHeader();
                    std::cout << *patient << '\n';
                    shownPatientIds.push_back(patientId);
                }
            }

            if (shownPatientIds.empty()) {
                std::cout << "Пациентов по вашим приёмам пока нет.\n";
            }
        }
        else if (choice == 3) {
            accountMenu();
        }
        else {
            std::cout << "Неизвестный пункт меню.\n";
        }
    }
}

// -------------------- Работа с пациентами --------------------

void Menu::patientsMenu() {
    while (true) {
        std::cout << "\n========== ПАЦИЕНТЫ =========="
                  << "\n1. Просмотреть всех пациентов"
                  << "\n2. Добавить пациента"
                  << "\n3. Найти пациента по ФИО"
                  << "\n4. Изменить данные пациента"
                  << "\n5. Удалить пациента"
                  << "\n6. Сортировать по ФИО"
                  << "\n0. Назад\n\n";

        int choice;
        try {
            choice = readInt("Выберите действие: ");
        }
        catch (const InputClosed&) {
            return;
        }
        catch (const std::exception& exception) {
            std::cout << "Ошибка ввода: " << exception.what() << '\n';
            continue;
        }

        if (choice == 0) {
            return;
        }

        executeAction([&]() {
            switch (choice) {
                case 1: {
                    const auto& patients = system.getPatients();
                    if (patients.empty()) {
                        std::cout << "Список пациентов пуст.\n";
                        break;
                    }
                    printPatientTableHeader();
                    for (const Patient& patient : patients) std::cout << patient << '\n';
                    break;
                }
                case 2: {
                    const int id = readPositiveId("ID пациента: ");
                    const std::string fullName = readRequiredLine("ФИО: ");
                    const DateTime birthDate = readDate("Дата рождения");
                    const std::string phone = readRequiredLine("Телефон: ");
                    const std::string address = readRequiredLine("Адрес: ");

                    std::unique_ptr<Person> person = PersonFactory::createPatient(
                        id, fullName, birthDate, phone, address);
                    const auto* patient = dynamic_cast<const Patient*>(person.get());
                    if (patient == nullptr) throw ValidationException("Фабрика вернула неверный тип пациента");
                    system.addPatient(*patient);
                    std::cout << "Пациент добавлен.\n";
                    break;
                }
                case 3: {
                    const std::string query = readRequiredLine("Введите ФИО или его часть: ");
                    const auto found = system.searchPatientsByName(query);
                    if (found.empty()) {
                        std::cout << "Пациенты не найдены.\n";
                    }
                    if (!found.empty()) {
                        printPatientTableHeader();
                        for (const Patient& patient : found) std::cout << patient << '\n';
                    }
                    break;
                }
                case 4: {
                    const int id = readPositiveId("ID пациента для изменения: ");
                    const Patient* oldPatient = system.findPatientById(id);
                    if (oldPatient == nullptr) {
                        throw NotFoundException("Пациент не найден");
                    }

                    const std::string fullName = readRequiredLine("Новое ФИО: ");
                    const DateTime birthDate = readDate("Новая дата рождения");
                    const std::string phone = readRequiredLine("Новый телефон: ");
                    const std::string address = readRequiredLine("Новый адрес: ");

                    Patient updated(id, fullName, birthDate, phone, address);
                    system.updatePatient(id, updated);
                    std::cout << "Данные пациента изменены.\n";
                    break;
                }
                case 5: {
                    const int id = readPositiveId("ID пациента для удаления: ");
                    if (readBool("Подтвердите удаление пациента №" + std::to_string(id))) {
                        system.deletePatient(id);
                        std::cout << "Пациент удалён.\n";
                    } else std::cout << "Удаление отменено.\n";
                    break;
                }
                case 6:
                    system.sortPatientsByName();
                    std::cout << "Пациенты отсортированы по ФИО.\n";
                    break;
                default:
                    std::cout << "Неизвестный пункт меню.\n";
                    break;
            }
        });
    }
}

// -------------------- Работа с врачами --------------------

void Menu::doctorsMenu(bool allowChanges) {
    while (true) {
        std::cout << "\n========== ВРАЧИ =========="
                  << "\n1. Просмотреть всех врачей"
                  << "\n2. Найти врача по ФИО"
                  << "\n3. Сортировать по ФИО"
                  << "\n7. Фильтр работающих врачей по специализации";
        if (allowChanges) {
            std::cout << "\n4. Добавить врача"
                      << "\n5. Изменить данные врача"
                      << "\n6. Удалить врача";
        }
        std::cout << "\n0. Назад\n";

        int choice;
        try {
            choice = readInt("Выберите действие: ");
        }
        catch (const InputClosed&) {
            return;
        }
        catch (const std::exception& exception) {
            std::cout << "Ошибка ввода: " << exception.what() << '\n';
            continue;
        }

        if (choice == 0) {
            return;
        }

        executeAction([&]() {
            switch (choice) {
                case 1: {
                    const auto& doctors = system.getDoctors();
                    if (doctors.empty()) {
                        std::cout << "Список врачей пуст.\n";
                        break;
                    }
                    printDoctorTableHeader();
                    for (const Doctor& doctor : doctors) std::cout << doctor << '\n';
                    break;
                }
                case 2: {
                    const std::string query = readRequiredLine("Введите ФИО или его часть: ");
                    const auto found = system.searchDoctorsByName(query);
                    if (found.empty()) {
                        std::cout << "Врачи не найдены.\n";
                    }
                    if (!found.empty()) {
                        printDoctorTableHeader();
                        for (const Doctor& doctor : found) std::cout << doctor << '\n';
                    }
                    break;
                }
                case 3:
                    system.sortDoctorsByName();
                    std::cout << "Врачи отсортированы по ФИО.\n";
                    break;
                case 7: {
                    const std::string specialization = readLine("Специализация (пусто — все работающие): ");
                    const auto found = system.getActiveDoctorsBySpecialization(specialization);
                    if (found.empty()) {
                        std::cout << "Врачи по фильтру не найдены.\n";
                    } else {
                        printDoctorTableHeader();
                        for (const Doctor& doctor : found) std::cout << doctor << '\n';
                    }
                    break;
                }
                case 4: {
                    if (!allowChanges) {
                        std::cout << "Недостаточно прав.\n";
                        break;
                    }

                    const int id = readPositiveId("ID врача: ");
                    const std::string fullName = readRequiredLine("ФИО: ");
                    const DateTime birthDate = readDate("Дата рождения");
                    const std::string phone = readRequiredLine("Телефон: ");
                    const bool employmentStatus = readBool("Работает ли врач");
                    const std::string qualification = readRequiredLine("Квалификация: ");
                    const std::string specialization = readRequiredLine("Специализация: ");

                    std::unique_ptr<Person> person = PersonFactory::createDoctor(
                        id, fullName, birthDate, phone, employmentStatus,
                        qualification, specialization);
                    const auto* doctor = dynamic_cast<const Doctor*>(person.get());
                    if (doctor == nullptr) throw ValidationException("Фабрика вернула неверный тип врача");
                    system.addDoctor(*doctor);
                    std::cout << "Врач добавлен.\n";
                    break;
                }
                case 5: {
                    if (!allowChanges) {
                        std::cout << "Недостаточно прав.\n";
                        break;
                    }

                    const int id = readPositiveId("ID врача для изменения: ");
                    if (system.findDoctorById(id) == nullptr) {
                        throw NotFoundException("Врач не найден");
                    }

                    const std::string fullName = readRequiredLine("Новое ФИО: ");
                    const DateTime birthDate = readDate("Новая дата рождения");
                    const std::string phone = readRequiredLine("Новый телефон: ");
                    const bool employmentStatus = readBool("Работает ли врач");
                    const std::string qualification = readRequiredLine("Новая квалификация: ");
                    const std::string specialization = readRequiredLine("Новая специализация: ");

                    Doctor updated(id, fullName, birthDate, phone,
                                   employmentStatus, qualification, specialization);
                    system.updateDoctor(id, updated);
                    std::cout << "Данные врача изменены.\n";
                    break;
                }
                case 6: {
                    if (!allowChanges) {
                        std::cout << "Недостаточно прав.\n";
                        break;
                    }
                    const int id = readPositiveId("ID врача для удаления: ");
                    if (readBool("Подтвердите удаление врача №" + std::to_string(id))) {
                        system.deleteDoctor(id);
                        std::cout << "Врач удалён.\n";
                    } else std::cout << "Удаление отменено.\n";
                    break;
                }
                default:
                    std::cout << "Неизвестный пункт меню.\n";
                    break;
            }
        });
    }
}

// -------------------- Работа с записями на приём --------------------

void Menu::appointmentsMenu(const User& user, bool allowChanges) {
    const bool isDoctor = user.getRole() == Role::Doctor;

    while (true) {
        std::cout << "\n========== ЗАПИСИ НА ПРИЁМ =========="
                  << "\n1. Просмотреть записи";
        if (!isDoctor && allowChanges) {
            std::cout << "\n2. Создать запись"
                      << "\n3. Изменить запись"
                      << "\n4. Удалить запись"
                      << "\n5. Найти записи за дату"
                      << "\n6. Сортировать по дате и времени";
        }
        std::cout << "\n0. Назад\n";

        int choice;
        try {
            choice = readInt("Выберите действие: ");
        }
        catch (const InputClosed&) {
            return;
        }
        catch (const std::exception& exception) {
            std::cout << "Ошибка ввода: " << exception.what() << '\n';
            continue;
        }

        if (choice == 0) {
            return;
        }

        executeAction([&]() {
            switch (choice) {
                case 1: {
                    std::vector<Appointment> appointments;
                    if (isDoctor) {
                        appointments = system.getAppointmentsByDoctor(user.getDoctorId());
                    }
                    else {
                        appointments = system.getAppointments();
                    }

                    if (appointments.empty()) {
                        std::cout << "Записей на приём нет.\n";
                        break;
                    }
                    printAppointmentTableHeader();
                    for (const Appointment& appointment : appointments) {
                        system.printAppointment(std::cout, appointment);
                    }
                    break;
                }
                case 2: {
                    if (isDoctor || !allowChanges) {
                        std::cout << "Недостаточно прав.\n";
                        break;
                    }
                    const int id = readPositiveId("ID записи: ");
                    const int patientId = readPositiveId("ID пациента: ");
                    const int doctorId = readPositiveId("ID врача: ");
                    const DateTime dateTime = readDateTime("Дата и время приёма");

                    Appointment appointment(id, patientId, doctorId, dateTime);
                    system.addAppointment(appointment);
                    std::cout << "Запись создана.\n";
                    break;
                }
                case 3: {
                    if (isDoctor || !allowChanges) {
                        std::cout << "Недостаточно прав.\n";
                        break;
                    }
                    const int id = readPositiveId("ID записи для изменения: ");
                    if (system.findAppointmentById(id) == nullptr) {
                        throw NotFoundException("Запись не найдена");
                    }
                    const int patientId = readPositiveId("Новый ID пациента: ");
                    const int doctorId = readPositiveId("Новый ID врача: ");
                    const DateTime dateTime = readDateTime("Новая дата и время приёма");

                    Appointment updated(id, patientId, doctorId, dateTime);
                    system.updateAppointment(id, updated);
                    std::cout << "Запись изменена.\n";
                    break;
                }
                case 4: {
                    if (isDoctor || !allowChanges) {
                        std::cout << "Недостаточно прав.\n";
                        break;
                    }
                    const int id = readPositiveId("ID записи для удаления: ");
                    if (readBool("Подтвердите удаление записи №" + std::to_string(id))) {
                        system.deleteAppointment(id);
                        std::cout << "Запись удалена.\n";
                    } else std::cout << "Удаление отменено.\n";
                    break;
                }
                case 5: {
                    if (isDoctor || !allowChanges) {
                        std::cout << "Недостаточно прав.\n";
                        break;
                    }
                    const DateTime date = readDate("Дата приёмов");
                    const auto found = system.getAppointmentsByDate(date);
                    if (found.empty()) {
                        std::cout << "На указанную дату записей нет.\n";
                    }
                    if (!found.empty()) printAppointmentTableHeader();
                    for (const Appointment& appointment : found) {
                        system.printAppointment(std::cout, appointment);
                    }
                    break;
                }
                case 6:
                    if (isDoctor || !allowChanges) {
                        std::cout << "Недостаточно прав.\n";
                        break;
                    }
                    system.sortAppointmentsByDateTime();
                    std::cout << "Записи отсортированы.\n";
                    break;
                default:
                    std::cout << "Неизвестный пункт меню.\n";
                    break;
            }
        });
    }
}

// -------------------- Отчёты --------------------

void Menu::reportsMenu() {
    while (true) {
        std::cout << "\n========== ОТЧЁТЫ =========="
                  << "\n1. Отчёт по пациентам"
                  << "\n2. Отчёт по врачам"
                  << "\n3. Отчёт по приёмам за дату"
                  << "\n4. Отчёт по загрузке врачей за период"
                  << "\n0. Назад\n";

        int choice;
        try {
            choice = readInt("Выберите действие: ");
        }
        catch (const InputClosed&) {
            return;
        }
        catch (const std::exception& exception) {
            std::cout << "Ошибка ввода: " << exception.what() << '\n';
            continue;
        }

        if (choice == 0) {
            return;
        }

        executeAction([&]() {
            switch (choice) {
                case 1:
                    std::cout << system.createPatientReport();
                    break;
                case 2:
                    std::cout << system.createDoctorReport();
                    break;
                case 3: {
                    const DateTime date = readDate("Дата отчёта");
                    std::cout << system.createAppointmentReport(date);
                    break;
                }
                case 4: {
                    const DateTime from = readDate("Начальная дата");
                    const DateTime to = readDate("Конечная дата");
                    std::cout << system.createDoctorLoadReport(from, to);
                    break;
                }
                default:
                    std::cout << "Неизвестный пункт меню.\n";
                    break;
            }
        });
    }
}

// -------------------- Пользователи --------------------

void Menu::accountMenu() {
    executeAction([&]() {
        const std::string current = readMaskedLine("Текущий пароль: ");
        const std::string next = readConfirmedPassword("учётной записи");
        system.changeOwnPassword(current, next);
        std::cout << "Пароль изменён.\n";
    });
}

void Menu::usersMenu() {
    while (true) {
        std::cout << "\n========== ПОЛЬЗОВАТЕЛИ =========="
                  << "\n1. Просмотреть учётные записи"
                  << "\n2. Создать учётную запись администратора"
                  << "\n3. Сбросить пароль пользователя"
                  << "\n4. Удалить учётную запись"
                  << "\n0. Назад\n";

        int choice;
        try {
            choice = readInt("Выберите действие: ");
        }
        catch (const InputClosed&) {
            return;
        }
        catch (const std::exception& exception) {
            std::cout << "Ошибка ввода: " << exception.what() << '\n';
            continue;
        }

        if (choice == 0) {
            return;
        }

        executeAction([&]() {
            switch (choice) {
                case 1: {
                    const auto& users = system.getUsers();
                    if (users.empty()) {
                        std::cout << "Учётных записей нет.\n";
                        break;
                    }
                    printTableHeader("Логин                    | Роль             | ID связанной записи");
                    for (const User& user : users) std::cout << user << '\n';
                    break;
                }
                case 2: {
                    const std::string login = readRequiredLine("Логин нового администратора: ");
                    const std::string password = readConfirmedPassword("нового администратора");
                    system.registerUser(login, password, Role::Administrator);
                    std::cout << "Администратор создан.\n";
                    break;
                }
                case 3: {
                    const std::string login = readRequiredLine("Логин пользователя: ");
                    const std::string password = readConfirmedPassword("новый");
                    system.resetUserPassword(login, password);
                    std::cout << "Пароль сброшен.\n";
                    break;
                }
                case 4: {
                    const std::string login = readRequiredLine("Логин учётной записи для удаления: ");
                    if (readBool("Подтвердите удаление учётной записи " + login)) {
                        system.deleteUser(login);
                        std::cout << "Учётная запись удалена.\n";
                    } else std::cout << "Удаление отменено.\n";
                    break;
                }
                default:
                    std::cout << "Неизвестный пункт меню.\n";
                    break;
            }
        });
    }
}

} // namespace clinic
