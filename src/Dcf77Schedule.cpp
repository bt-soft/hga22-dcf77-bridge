/**
 * @file Dcf77Schedule.cpp
 * @brief A HGA22-időből DCF77-perckereteket állít elő.
 */
#include "Dcf77Schedule.h"
#include "Dcf77Encoder.h"

namespace {
/**
 * @brief A helyi időből vizsgálja a UTC-hónapváltás körüli védett percet.
 * @param time Az érvényes helyi idő az aktuális nyáriidő-jelzővel.
 * @return Igaz, ha az adott UTC-perc a védett időszakban van.
 */
bool isLeapGuardedMinute(const HgaTime &time) {
    constexpr uint8_t WINTER_UTC_OFFSET_HOURS = 1U;
    constexpr uint8_t SUMMER_UTC_OFFSET_HOURS = 2U;
    const uint8_t offset = time.summerTime ? SUMMER_UTC_OFFSET_HOURS : WINTER_UTC_OFFSET_HOURS;
    uint16_t year = time.year;
    uint8_t month = time.month;
    uint8_t day = time.day;
    uint8_t hour = time.hour;
    if (hour < offset) {
        hour = static_cast<uint8_t>(hour + 24U - offset);
        if (day > 1U) {
            --day;
        } else {
            if (month == 1U) {
                month = 12U;
                --year;
            } else {
                --month;
            }
            day = hgaDaysInMonth(year, month);
        }
    } else {
        hour -= offset;
    }
    return (day == hgaDaysInMonth(year, month) && hour == 23U) ||
           (day == 1U && hour == 0U && time.minute == 0U);
}
} // namespace

/**
 * @brief Az ötperces adás minden percét összeveti a védett UTC-időablakkal.
 * @param start Az első adási perc érvényes helyi kezdete.
 * @return Igaz, ha az adás nem érinti a lehetséges szökőmásodperc időablakát.
 */
bool Dcf77Schedule::leapWindowClear(const HgaTime &start) {
    HgaTime current = start;
    for (uint8_t minute = 0; minute <= MINUTES; ++minute) {
        if (isLeapGuardedMinute(current)) {
            return false;
        }
        for (uint8_t second = 0; second < SECONDS_PER_MINUTE; ++second) {
            hgaAdvanceEuropeanSecond(current);
        }
    }
    return true;
}

/**
 * @brief Öt egymást követő DCF77-perchez elkészíti az adatkereteket.
 *
 * A HGA22-től kapott időt percenként továbbfuttatja, és az így kapott
 * hétköznapot, valamint nyáriidő-jelzőt kódolja. Az európai óraátállást
 * előre jelzi, a lehetséges szökőmásodperc körül elutasítja az adást.
 * @param start Az első adási perc érvényes helyi kezdete, nulla másodperccel.
 * @param[out] frames Az öt perc 59-59 adatbitje; hibánál nem használható.
 * @return Igaz, ha a kezdőidő és az összes következő perc kódolható.
 */
bool Dcf77Schedule::prepare(const HgaTime &start, uint8_t (&frames)[MINUTES][FRAME_BITS]) {

    // Az első perc kódolása
    if (Dcf77Encoder::encode(start, false, false, frames[0]) != Dcf77EncodeResult::OK) {
        return false;
    }
    if (!leapWindowClear(start)) {
        return false;
    }

    HgaTime current = start;
    for (uint8_t minute = 0; minute < MINUTES; ++minute) {
        const bool dstChangeAnnounced = hgaEuropeanDstAnnounced(current);
        HgaTime next = current;
        for (uint8_t second = 0; second < SECONDS_PER_MINUTE; ++second) {
            hgaAdvanceEuropeanSecond(next);
        }
        if (Dcf77Encoder::encode(next, dstChangeAnnounced, false, frames[minute]) != Dcf77EncodeResult::OK) {
            return false;
        }
        current = next;
    }
    return true;
}
