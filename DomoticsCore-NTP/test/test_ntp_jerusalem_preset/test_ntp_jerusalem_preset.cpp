/**
 * @file test_ntp_jerusalem_preset.cpp
 * @brief The timezone presets the settings card offers: "Jerusalem" changes
 *        hour on Israel's own dates, and the other 28 presets keep their rule.
 *
 * The host's C library applies the POSIX rule, as in test_ntp_local_time; the
 * clock is the stub's, set per instant. Only the computer's C library is
 * proven here, not a board's.
 */

#include <unity.h>
#include <cstring>
#include <string>
#include <DomoticsCore/Core.h>
#include <DomoticsCore/NTP.h>
#include <DomoticsCore/NTPWebUI.h>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

// Asia/Jerusalem in 2027, as the system timezone database gives it:
//   IST (+02:00) until Friday 26 March 02:00 local = 2027-03-26 00:00:00 UTC,
//   IDT (+03:00) until Sunday 31 October 02:00 local = 2027-10-30 23:00:00 UTC.
static const time_t kYearStart   = 1798761600;  // 2027-01-01 00:00:00 UTC
static const time_t kYearEnd     = 1830297600;  // 2028-01-01 00:00:00 UTC
static const time_t kSpring      = 1806019200;  // 2027-03-26 00:00:00 UTC
static const time_t kAutumn      = 1824937200;  // 2027-10-30 23:00:00 UTC
static const int    kStandard    = 2 * 3600;
static const int    kSummer      = 3 * 3600;

static const char* presetNamed(const char* friendly) {
    for (size_t i = 0; i < WebUI::TIMEZONE_LOOKUP_COUNT; ++i) {
        if (strcmp(WebUI::TIMEZONE_LOOKUP[i].friendly, friendly) == 0) {
            return WebUI::TIMEZONE_LOOKUP[i].posix;
        }
    }
    return nullptr;
}

void setUp() { HAL::NTPImpl::clockForTest() = 0; }
void tearDown() { HAL::NTPImpl::clockForTest() = 0; }

// A component set to `tz`, whose clock reads `at` and that has seen a sync.
struct Synced {
    NTPComponent ntp;
    explicit Synced(const char* tz, time_t at) : ntp(config(tz)) {
        HAL::NTPImpl::clockForTest() = at;
        ntp.begin();
        ntp.loop();
        TEST_ASSERT_TRUE_MESSAGE(ntp.isSynced(), "the fixture's component never synced");
    }
    static NTPConfig config(const char* tz) {
        NTPConfig cfg;
        cfg.timezone = tz;
        return cfg;
    }
    void at(time_t t) { HAL::NTPImpl::clockForTest() = t; }
    ~Synced() { ntp.shutdown(); }
};

static void expectOffsetAt(Synced& s, time_t t, int expected, const char* when) {
    s.at(t);
    TEST_ASSERT_EQUAL_INT_MESSAGE(expected, s.ntp.getGMTOffset(), when);
}

// Scenario: Jerusalem follows its real rule.
// Given the timezone preset "Jerusalem" applied to the clock,
// When local time is computed at fixed instants on each side of the two
//   2027 changes,
// Then the offset is that of Asia/Jerusalem: +02:00, +03:00 from 26 March
//   00:00 UTC, +02:00 again from 30 October 23:00 UTC.
// Clauses and the assertion that fails if each is wrong:
//   - the preset is the one named "Jerusalem": presetNamed, asserted not null;
//   - the summer starts not before 26 March 00:00 UTC: 25 March 22:00 and
//     23:59:59 UTC are +02:00 (today's rule says +03:00 there);
//   - the summer starts at 26 March 00:00 UTC: +03:00 there;
//   - the summer lasts until 30 October 22:59:59 UTC: 28 October 21:00 UTC
//     and 30 October 22:59:59 UTC are +03:00 (today's rule says +02:00);
//   - it ends at 30 October 23:00 UTC: +02:00 there.
// Cheapest wrong change: shift one date only; the other side's instant fails.
void test_jerusalem_changes_hour_on_its_2027_dates() {
    const char* tz = presetNamed("Jerusalem");
    TEST_ASSERT_NOT_NULL_MESSAGE(tz, "no preset is named Jerusalem");
    Synced s(tz, kYearStart);

    expectOffsetAt(s, 1806012000, kStandard, "2027-03-25 22:00:00 UTC");
    expectOffsetAt(s, 1806019199, kStandard, "2027-03-25 23:59:59 UTC");
    expectOffsetAt(s, 1806019200, kSummer,   "2027-03-26 00:00:00 UTC");
    expectOffsetAt(s, 1806022800, kSummer,   "2027-03-26 01:00:00 UTC");
    expectOffsetAt(s, 1824757200, kSummer,   "2027-10-28 21:00:00 UTC");
    expectOffsetAt(s, 1824937199, kSummer,   "2027-10-30 22:59:59 UTC");
    expectOffsetAt(s, 1824937200, kStandard, "2027-10-30 23:00:00 UTC");
    expectOffsetAt(s, 1824940800, kStandard, "2027-10-31 00:00:00 UTC");
}

// Scenario: Jerusalem follows its real rule.
// Given the timezone preset "Jerusalem" applied to the clock,
// When local time is computed for every hour of 2027,
// Then the offset at each hour equals Asia/Jerusalem's: +03:00 from
//   kSpring (inclusive) to kAutumn (exclusive), +02:00 otherwise.
// Clauses: every hour of the year is checked (loop over kYearStart to
//   kYearEnd, the count of hours asserted as 8760); each hour's offset is
//   asserted against the dates written above, the failing hour named.
// Cheapest wrong change: a rule right at the two changes but wrong elsewhere
//   in the year (a third change, a wrong standard offset) fails here.
void test_jerusalem_matches_its_offset_at_every_hour_of_2027() {
    const char* tz = presetNamed("Jerusalem");
    TEST_ASSERT_NOT_NULL_MESSAGE(tz, "no preset is named Jerusalem");
    Synced s(tz, kYearStart);

    int hours = 0;
    for (time_t t = kYearStart; t < kYearEnd; t += 3600, ++hours) {
        const int expected = (t >= kSpring && t < kAutumn) ? kSummer : kStandard;
        s.at(t);
        const int actual = s.ntp.getGMTOffset();
        if (actual != expected) {
            char msg[96];
            snprintf(msg, sizeof(msg), "wrong offset at %lld (hour %d of 2027)",
                     (long long)t, hours);
            TEST_ASSERT_EQUAL_INT_MESSAGE(expected, actual, msg);
        }
    }
    TEST_ASSERT_EQUAL_INT(8760, hours);
}

// Scenario: the other presets stay right (kept as today).
// Given the 28 presets other than "Jerusalem",
// When the preset table is read,
// Then each name holds the same POSIX rule as before.
// Clauses: each of the 28 names is found (not null) and holds exactly its
//   former rule (string equality); the table holds those 28 and Jerusalem,
//   no more (count 29).
// Cheapest wrong change: editing another row by mistake fails its equality.
void test_the_other_presets_keep_their_rule() {
    struct Row { const char* friendly; const char* posix; };
    static const Row kBefore[] = {
        {"UTC", "UTC0"},
        {"London", "WET0WEST,M3.5.0/1,M10.5.0"},
        {"Paris (CET)", "CET-1CEST,M3.5.0,M10.5.0/3"},
        {"Athens (EET)", "EET-2EEST,M3.5.0/3,M10.5.0/4"},
        {"Moscow", "MSK-3"},
        {"New York", "EST5EDT,M3.2.0,M11.1.0"},
        {"Chicago", "CST6CDT,M3.2.0,M11.1.0"},
        {"Denver", "MST7MDT,M3.2.0,M11.1.0"},
        {"Los Angeles", "PST8PDT,M3.2.0,M11.1.0"},
        {"Anchorage", "AKST9AKDT,M3.2.0,M11.1.0"},
        {"Honolulu", "HST10"},
        {"Sao Paulo", "<-03>3"},
        {"Shanghai", "CST-8"},
        {"Tokyo", "JST-9"},
        {"Seoul", "KST-9"},
        {"India", "IST-5:30"},
        {"Karachi", "PKT-5"},
        {"Bangkok", "<+07>-7"},
        {"Jakarta", "WIB-7"},
        {"Dubai", "GST-4"},
        {"Sydney", "AEST-10AEDT,M10.1.0,M4.1.0/3"},
        {"Adelaide", "ACST-9:30ACDT,M10.1.0,M4.1.0/3"},
        {"Perth", "AWST-8"},
        {"Auckland", "NZST-12NZDT,M9.5.0,M4.1.0/3"},
        {"Nairobi", "EAT-3"},
        {"Johannesburg", "SAST-2"},
        {"Lagos", "WAT-1"},
        {"Riyadh", "<+03>-3"},
    };
    TEST_ASSERT_EQUAL_size_t(28, sizeof(kBefore) / sizeof(kBefore[0]));
    for (const Row& row : kBefore) {
        const char* posix = presetNamed(row.friendly);
        TEST_ASSERT_NOT_NULL_MESSAGE(posix, row.friendly);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(row.posix, posix, row.friendly);
    }
    TEST_ASSERT_EQUAL_size_t(29, WebUI::TIMEZONE_LOOKUP_COUNT);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_jerusalem_changes_hour_on_its_2027_dates);
    RUN_TEST(test_jerusalem_matches_its_offset_at_every_hour_of_2027);
    RUN_TEST(test_the_other_presets_keep_their_rule);
    return UNITY_END();
}
