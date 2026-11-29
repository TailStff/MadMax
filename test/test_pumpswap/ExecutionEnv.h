#ifndef EXECUTIONENV
#define EXECUTIONENV

#include <cstdint>

class DateTime
{
public:
    DateTime() = default;

    DateTime(int16_t year, int8_t month, int8_t day,
             int8_t hour, int8_t minute, int8_t second)
        : year_(year), month_(month), day_(day), hour_(hour), minute_(minute), second_(second)
    {
    }

    uint16_t year() const { return static_cast<uint16_t>(year_); }
    uint8_t month() const { return static_cast<uint8_t>(month_); }
    uint8_t day() const { return static_cast<uint8_t>(day_); }
    uint8_t hour() const { return static_cast<uint8_t>(hour_); }
    uint8_t minute() const { return static_cast<uint8_t>(minute_); }
    uint8_t dayOfTheWeek() const { return 0; }

    friend bool operator>(const DateTime &left, const DateTime &right)
    {
        return left.key() > right.key();
    }

    friend bool operator<=(const DateTime &left, const DateTime &right)
    {
        return left.key() <= right.key();
    }

private:
    int64_t key() const
    {
        int64_t value = year_;
        value = value * 13 + month_;
        value = value * 32 + day_;
        value = value * 24 + hour_;
        value = value * 60 + minute_;
        return value * 60 + second_;
    }

    int16_t year_ = 2000;
    int8_t month_ = 1;
    int8_t day_ = 1;
    int8_t hour_ = 0;
    int8_t minute_ = 0;
    int8_t second_ = 0;
};

class ExecutionEnv
{
public:
    virtual ~ExecutionEnv() = default;

    virtual int64_t GetTicks() { return ticks_; }
    virtual uint16_t GetCycle() { return cycleMs_; }

    DateTime getDateTime() { return now_; }
    uint8_t getSecond() { return 10; }
    uint8_t getMinute() { return now_.minute(); }
    uint8_t getHour() { return now_.hour(); }
    uint8_t getDay() { return now_.day(); }
    uint8_t getMonth() { return now_.month(); }
    uint16_t getYear() { return now_.year(); }

protected:
    int64_t ticks_ = 0;
    uint16_t cycleMs_ = 100;
    DateTime now_{2000, 1, 1, 0, 0, 10};
};

#endif // EXECUTIONENV
