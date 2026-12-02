#include "DateTime.h"

#include <iomanip>
#include <istream>
#include <ostream>
#include <sstream>
#include <stdexcept>
#include <tuple>

namespace clinic {

DateTime::DateTime(int year, int month, int day)
    : DateTime(year, month, day, 0, 0) {
}

DateTime::DateTime(int year, int month, int day, int hour, int minute)
    : year(year),
      month(month),
      day(day),
      hour(hour),
      minute(minute) {
    if (!isValid()) {
        throw std::invalid_argument("Некорректная дата или время");
    }
}

int DateTime::getYear() const {
    return year;
}

int DateTime::getMonth() const {
    return month;
}

int DateTime::getDay() const {
    return day;
}

int DateTime::getHour() const {
    return hour;
}

int DateTime::getMinute() const {
    return minute;
}

bool DateTime::isValid() const {
    if (year < 1 || month < 1 || month > 12) {
        return false;
    }

    const int maxDay = getDaysInMonth(month, year);
    if (day < 1 || day > maxDay) {
        return false;
    }

    return hour >= 0 && hour < HOURS_PER_DAY &&
           minute >= 0 && minute < MINUTES_PER_HOUR;
}

bool DateTime::isLeapYear(int year) {
    return (year % 400 == 0) ||
           (year % 4 == 0 && year % 100 != 0);
}

int DateTime::getDaysInMonth(int month, int year) {
    switch (month) {
        case 1:
        case 3:
        case 5:
        case 7:
        case 8:
        case 10:
        case 12:
            return 31;
        case 4:
        case 6:
        case 9:
        case 11:
            return 30;
        case 2:
            return isLeapYear(year) ? 29 : 28;
        default:
            return 0;
    }
}

std::string DateTime::toDateString() const {
    std::ostringstream out;
    out << std::setfill('0')
        << std::setw(2) << day << '.'
        << std::setw(2) << month << '.'
        << std::setw(4) << year;
    return out.str();
}

std::string DateTime::toDateTimeString() const {
    std::ostringstream out;
    out << toDateString() << ' '
        << std::setfill('0')
        << std::setw(2) << hour << ':'
        << std::setw(2) << minute;
    return out.str();
}

bool DateTime::operator==(const DateTime& other) const {
    return std::tie(year, month, day, hour, minute) ==
           std::tie(other.year, other.month, other.day,
                    other.hour, other.minute);
}

bool DateTime::operator!=(const DateTime& other) const {
    return !(*this == other);
}

bool DateTime::operator<(const DateTime& other) const {
    return std::tie(year, month, day, hour, minute) <
           std::tie(other.year, other.month, other.day,
                    other.hour, other.minute);
}

bool DateTime::operator>(const DateTime& other) const {
    return other < *this;
}

bool DateTime::operator<=(const DateTime& other) const {
    return !(other < *this);
}

bool DateTime::operator>=(const DateTime& other) const {
    return !(*this < other);
}

std::ostream& operator<<(std::ostream& out, const DateTime& dateTime) {
    out << std::setfill('0')
        << std::setw(4) << dateTime.year << '-'
        << std::setw(2) << dateTime.month << '-'
        << std::setw(2) << dateTime.day << ' '
        << std::setw(2) << dateTime.hour << ':'
        << std::setw(2) << dateTime.minute;
    return out;
}

std::istream& operator>>(std::istream& in, DateTime& dateTime) {
    std::string datePart;
    std::string timePart;

    if (!(in >> datePart >> timePart)) {
        return in;
    }

    int year = 0;
    int month = 0;
    int day = 0;
    int hour = 0;
    int minute = 0;
    char firstDateSeparator = '\0';
    char secondDateSeparator = '\0';
    char timeSeparator = '\0';

    std::istringstream dateStream(datePart);
    std::istringstream timeStream(timePart);

    if (!(dateStream >> year >> firstDateSeparator >> month
                      >> secondDateSeparator >> day) ||
        firstDateSeparator != '-' || secondDateSeparator != '-') {
        in.setstate(std::ios::failbit);
        return in;
    }

    if (!(timeStream >> hour >> timeSeparator >> minute) ||
        timeSeparator != ':') {
        in.setstate(std::ios::failbit);
        return in;
    }

    dateStream >> std::ws;
    timeStream >> std::ws;
    if (!dateStream.eof() || !timeStream.eof()) {
        in.setstate(std::ios::failbit);
        return in;
    }

    try {
        DateTime parsed(year, month, day, hour, minute);
        dateTime = parsed;
    } catch (const std::invalid_argument&) {
        in.setstate(std::ios::failbit);
    }

    return in;
}

}
