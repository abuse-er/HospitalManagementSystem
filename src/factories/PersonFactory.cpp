#include "PersonFactory.h"

namespace clinic {

    std::unique_ptr<Person> PersonFactory::createPatient(
        int id,
        const std::string& fullName,
        const DateTime& birthDate,
        const std::string& phone,
        const std::string& address
    ) {
        return std::make_unique<Patient>(
            id,
            fullName,
            birthDate,
            phone,
            address
        );
    }


    std::unique_ptr<Person> PersonFactory::createDoctor(
        int id,
        const std::string& fullName,
        const DateTime& birthDate,
        const std::string& phone,
        bool employmentStatus,
        const std::string& qualification,
        const std::string& specialization
    ) {
        return std::make_unique<Doctor>(
            id,
            fullName,
            birthDate,
            phone,
            employmentStatus,
            qualification,
            specialization
        );
    }

}