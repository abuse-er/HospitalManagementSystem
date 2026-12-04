#pragma once

#include <string>

namespace clinic::detail {

std::string normalizeCase(const std::string& value);
bool isValidLogin(const std::string& login);

} // namespace clinic::detail
