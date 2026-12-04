#pragma once

#include <ostream>
#include <sstream>
#include <string>

namespace clinic {

template <typename Value>
void writeTableCell(std::ostream& out, const Value& value, std::size_t width) {
    std::ostringstream cell;
    cell << value;
    const std::string text = cell.str();
    std::size_t characters = 0;
    for (unsigned char byte : text) {
        if ((byte & 0xC0) != 0x80) ++characters;
    }
    out << text;
    if (characters < width) out << std::string(width - characters, ' ');
}

}
