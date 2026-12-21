# Test that the weekday is computed correctly when the date comes from machine.RTC.
#
# Some ports (eg samd) compute the weekday from the RTC date fields when
# time.localtime() is called without an argument, which is a different code
# path to time.localtime(timestamp).  Check both against an independently
# computed weekday.

try:
    import time
    from machine import RTC

    time.localtime
    time.mktime
except (ImportError, AttributeError):
    print("SKIP")
    raise SystemExit

DAYS_BEFORE_MONTH = (0, 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334)


def is_leap(year):
    return year % 4 == 0 and (year % 100 != 0 or year % 400 == 0)


# Return the weekday (0=Monday ... 6=Sunday) for a date in the range 2000-2099.
def expected_weekday(year, month, day):
    days = (year - 2000) * 365 + (year - 1997) // 4  # leap days in 2000..year-1
    days += DAYS_BEFORE_MONTH[month] + day - 1
    if month > 2 and is_leap(year):
        days += 1
    return (days + 5) % 7  # 2000-01-01 was a Saturday


# Interesting dates in every year of the range all RTCs support (the samd RTC
# has a 6-bit year field so only supports 2000-2063): around month boundaries,
# around the leap day and the end of the year, plus every weekday of one week.
# Use a generator to keep memory use low.
def dates():
    for year in range(2000, 2064):
        yield year, 1, 1
        yield year, 2, 28
        if is_leap(year):
            yield year, 2, 29
        yield year, 3, 1
        yield year, 6, 30
        yield year, 12, 31
    for day in range(1, 8):
        yield 2024, 7, day


rtc = RTC()

# Save datetime.
orig_datetime = rtc.datetime()

num_dates = 0
num_bad_rtc = 0
num_bad_timestamp = 0
for year, month, day in dates():
    num_dates += 1
    wday = expected_weekday(year, month, day)

    # Weekday given to the RTC uses 1=Monday ... 7=Sunday: ports that store it
    # (eg stm32) need it to be correct, other ports ignore it.
    rtc.datetime((year, month, day, wday + 1, 12, 0, 0, 0))
    tm = time.localtime()
    if tm[0:3] != (year, month, day) or tm[6] != wday:
        print("RTC:", (year, month, day), "expected wday", wday, "got", tm)
        num_bad_rtc += 1

    tm = time.localtime(time.mktime((year, month, day, 12, 0, 0, 0, 0, -1)))
    if tm[0:3] != (year, month, day) or tm[6] != wday:
        print("timestamp:", (year, month, day), "expected wday", wday, "got", tm)
        num_bad_timestamp += 1

# Restore datetime.
rtc.datetime(orig_datetime)

print("tested", num_dates, "dates")
print("RTC failures:", num_bad_rtc)
print("timestamp failures:", num_bad_timestamp)
