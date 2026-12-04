#include "presentation/Menu.h"
#include "system/ClinicSystem.h"
#include "domain/Person.h"
#include "exceptions/AppException.h"
#ifdef _WIN32
#include <windows.h>
#endif

#include <exception>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#ifdef _WIN32
#include <conio.h>
#else
#include <termios.h>
#include <unistd.h>
#endif

namespace {
std::string readMasked(const std::string& prompt);

std::string readRequiredLine(const std::string& prompt) {
    for (;;) {
        std::cout << prompt;
        std::string value;
        if (!std::getline(std::cin, value)) throw std::runtime_error("Ввод завершён");
        if (!value.empty()) return value;
        std::cout << "Ошибка: поле не должно быть пустым. Повторите ввод.\n";
    }
}

int readPositiveInt(const std::string& prompt);

std::string readAvailableLogin(const clinic::ClinicSystem& system) {
    for (;;) {
        const std::string login = readRequiredLine("Логин: ");
        if (system.isLoginAvailable(login)) return login;
        std::cout << "Ошибка: используйте английские буквы, цифры, _ или -; также логин может быть занят.\n";
    }
}

int readAvailablePatientId(const clinic::ClinicSystem& system) {
    for (;;) {
        const int id = readPositiveInt("ID пациента: ");
        if (system.isPatientIdAvailable(id)) return id;
        std::cout << "Ошибка: пациент с таким ID уже существует. Введите другой ID.\n";
    }
}

int readPositiveInt(const std::string& prompt) {
    for (;;) {
        std::cout << prompt;
        std::string line;
        if (!std::getline(std::cin, line)) throw std::runtime_error("Ввод завершён");
        std::istringstream input(line);
        int value = 0;
        char extra = '\0';
        if ((input >> value) && !(input >> extra) && value > 0) return value;
        std::cout << "Ошибка: введите положительное целое число. Повторите ввод.\n";
    }
}

clinic::DateTime readBirthDate() {
    for (;;) {
        std::cout << "Дата рождения (ГГГГ-ММ-ДД): ";
        std::string text;
        if (!std::getline(std::cin, text)) throw std::runtime_error("Ввод завершён");
        std::istringstream input(text + " 00:00");
        clinic::DateTime date(2000, 1, 1);
        if (input >> date) {
            input >> std::ws;
            if (input.eof()) return date;
        }
        std::cout << "Ошибка: укажите существующую дату в формате ГГГГ-ММ-ДД. Повторите ввод.\n";
    }
}

std::string readConfirmedPassword(const std::string& label) {
    for (;;) {
        const std::string password = readMasked("Задайте пароль " + label + ": ");
        if (password.empty()) {
            std::cout << "Ошибка: пароль не может быть пустым. Повторите ввод.\n";
            continue;
        }
        const std::string confirmation = readMasked("Повторите пароль " + label + ": ");
        if (password == confirmation) return password;
        std::cout << "Ошибка: пароли не совпадают. Введите пароль ещё раз.\n";
    }
}

std::string readMasked(const std::string& prompt) {
    std::cout << prompt << std::flush;
    std::string value;
#ifdef _WIN32
    for (;;) {
        const int ch = _getch();
        if (ch == '\r' || ch == '\n') break;
        if (ch == '\b') { if (!value.empty()) { value.pop_back(); std::cout << "\b \b"; } continue; }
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
}

int main() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif
    std::ios::sync_with_stdio(false);

    try {
        clinic::ClinicSystem system("data");
        std::cout << "========================================\n"
                  << "  Система учета пациентов поликлиники\n"
                  << "========================================\n";
        if (!system.hasUsers()) {
            std::cout << "Первоначальная настройка: будет создан администратор root.\n";
            const std::string password = readConfirmedPassword("root");
            system.createInitialAdministrator("root", password);
            std::cout << "Администратор root создан.\n";
        }
        clinic::Menu menu(system);
        for (;;) {
            std::cout << "\n1. Войти\n2. Регистрация пациента\n0. Выход\n";
            std::string choice; std::getline(std::cin, choice);
            if (choice == "0" || !std::cin) break;
            if (choice == "2") {
                try {
                    const std::string login = readAvailableLogin(system);
                    const std::string password = readConfirmedPassword("учётной записи");
                    const int id = readAvailablePatientId(system);
                    const std::string fullName = readRequiredLine("ФИО: ");
                    const clinic::DateTime birthDate = readBirthDate();
                    const std::string phone = readRequiredLine("Телефон: ");
                    const std::string address = readRequiredLine("Адрес: ");
                    clinic::Patient patient(id, fullName, birthDate, phone, address);
                    system.registerPatientAccount(login, password, patient);
                    std::cout << "Учётная запись создана. Теперь войдите в систему.\n";
                } catch (const std::exception& e) {
                    std::cout << "Ошибка регистрации: " << e.what() << '\n';
                }
                continue;
            }
            if (choice == "1") {
                std::string login; std::cout << "Логин: "; std::getline(std::cin, login);
                const std::string password = readMasked("Пароль: ");
                const clinic::User* user = system.authenticate(login, password);
                if (!user) { std::cout << "Неверный логин или пароль.\n"; continue; }
                menu.run(*user);
                system.logout();
            } else std::cout << "Неизвестный пункт меню.\n";
        }
        system.saveData();
    } catch (const clinic::AppException& e) {
        std::cerr << "Ошибка приложения: " << e.what() << '\n'; return 1;
    } catch (const std::exception& e) {
        std::cerr << "Непредвиденная ошибка: " << e.what() << '\n'; return 1;
    }
    return 0;
}