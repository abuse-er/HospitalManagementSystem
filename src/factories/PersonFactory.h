#pragma once

#include "../domain/Person.h"
#include <memory>
#include <string>

namespace clinic {

    class PersonFactory {
    public:
        static std::unique_ptr<Person> createPatient(
            int id,
            const std::string& fullName,
            const DateTime& birthDate,
            const std::string& phone,
            const std::string& address
        );

        static std::unique_ptr<Person> createDoctor(
            int id,
            const std::string& fullName,
            const DateTime& birthDate,
            const std::string& phone,
            bool employmentStatus,
            const std::string& qualification,
            const std::string& specialization
        );
    };

}