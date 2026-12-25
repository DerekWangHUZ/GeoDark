#include "settings.h"

#include <cmath>
#include <cstdio>

#define CHECK(expression) do { \
    if (!(expression)) { \
        std::fprintf(stderr, "CHECK failed at line %d: %s\n", __LINE__, #expression); \
        return 1; \
    } \
} while (false)

int main() {
    double value = 0.0;
    CHECK(geodark::parse_coordinate(L"31.230416", -90.0, 90.0, value));
    CHECK(std::fabs(value - 31.230416) < 1e-9);
    CHECK(geodark::parse_coordinate(L"  -90  ", -90.0, 90.0, value));
    CHECK(value == -90.0);
    CHECK(geodark::parse_coordinate(L"180.0", -180.0, 180.0, value));
    CHECK(value == 180.0);

    CHECK(!geodark::parse_coordinate(L"", -90.0, 90.0, value));
    CHECK(!geodark::parse_coordinate(L"   ", -90.0, 90.0, value));
    CHECK(!geodark::parse_coordinate(L"90.0001", -90.0, 90.0, value));
    CHECK(!geodark::parse_coordinate(L"-180.5", -180.0, 180.0, value));
    CHECK(!geodark::parse_coordinate(L"31.23abc", -90.0, 90.0, value));
    CHECK(!geodark::parse_coordinate(L"NaN", -90.0, 90.0, value));
    CHECK(!geodark::parse_coordinate(L"inf", -90.0, 90.0, value));

    int offset = 0;
    CHECK(geodark::parse_offset_minutes(L"0", offset) && offset == 0);
    CHECK(geodark::parse_offset_minutes(L"-120", offset) && offset == -120);
    CHECK(geodark::parse_offset_minutes(L" +45 ", offset) && offset == 45);
    CHECK(geodark::parse_offset_minutes(L"120", offset) && offset == 120);
    CHECK(!geodark::parse_offset_minutes(L"", offset));
    CHECK(!geodark::parse_offset_minutes(L"121", offset));
    CHECK(!geodark::parse_offset_minutes(L"-121", offset));
    CHECK(!geodark::parse_offset_minutes(L"15.5", offset));
    CHECK(!geodark::parse_offset_minutes(L"abc", offset));

    CHECK(geodark::format_local_time(0) == L"—");
    CHECK(geodark::format_local_time(-10) == L"—");
    CHECK(geodark::format_local_clock_hms().size() == 8);
    return 0;
}
