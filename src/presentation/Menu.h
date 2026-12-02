#pragma once

namespace clinic {

class ClinicSystem;
class User;

class Menu {
public:
    explicit Menu(ClinicSystem& system);

    // Вызывается после успешной авторизации пользователя.
    void run(const User& authenticatedUser);

private:
    ClinicSystem& system;

    void administratorMenu(const User& user);
    void doctorMenu(const User& user);
    void patientMenu(const User& user);

    void patientsMenu();
    void doctorsMenu(bool allowChanges);
    void appointmentsMenu(const User& user, bool allowChanges);
    void reportsMenu();
    void usersMenu();
    void accountMenu();
};

}
