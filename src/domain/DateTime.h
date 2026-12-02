#pragma once

#include <iosfwd>
#include <string>

namespace clinic {

class DateTime {
private:
    int year;
    int month;
    int day;
    int hour;
    int minute;

public:
    static constexpr int MINUTES_PER_HOUR = 60;
    static constexpr int HOURS_PER_DAY = 24;

    // Дата без явно заданного времени: часы и минуты устанавливаются в 0.
    DateTime(int year, int month, int day);

    // Дата и время.
    DateTime(int year, int month, int day, int hour, int minute);

    int getYear() const;
    int getMonth() const;
    int getDay() const;
    int getHour() const;
    int getMinute() const;

    bool isValid() const;

    static bool isLeapYear(int year);
    static int getDaysInMonth(int month, int year);

    std::string toDateString() const;
    std::string toDateTimeString() const;

    bool operator==(const DateTime& other) const;
    bool operator!=(const DateTime& other) const;
    bool operator<(const DateTime& other) const;
    bool operator>(const DateTime& other) const;
    bool operator<=(const DateTime& other) const;
    bool operator>=(const DateTime& other) const;

    // Формат потока: YYYY-MM-DD HH:MM.
    friend std::ostream& operator<<(std::ostream& out,
                                    const DateTime& dateTime);
    friend std::istream& operator>>(std::istream& in,
                                    DateTime& dateTime);
};

}
