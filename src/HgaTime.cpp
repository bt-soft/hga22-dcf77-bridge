/**
 * @file HgaTime.cpp
 * @brief HGA időkezelés.
 */
#include "HgaTime.h"

/**
 * @brief Visszaadja a hónap napjainak számát a megadott év és hónap alapján.
 * @param year A vizsgált teljes évszám.
 * @param month A hónap sorszáma, 1–12.
 * @return A hónap napjainak száma, érvénytelen hónap esetén 0.
 */
uint8_t hgaDaysInMonth(uint16_t year, uint8_t month) {

    // A hónap napjainak számát tároló tömb, szökőév figyelembevétele nélkül
    static const uint8_t days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};

    // Szökőév esetén a február napjainak számát módosítjuk
    if (month < 1 || month > 12) {
        return 0;
    }

    // A hónap napjainak számát a tömbből vesszük, és ha február és szökőév, hozzáadunk 1-et.
    return days[month - 1] + (month == 2 && hgaLeapYear(year));
}

/**
 * @brief Egy másodperccel növeli az érvényes időt, kezelve a naptári átlépéseket.
 *
 * A nyári idő jelzőjét nem módosítja, és az időszámítás-váltást nem számolja.
 * @param[in,out] t A módosítandó dátumot és időt tartalmazó struktúra.
 */
void hgaAdvanceSecond(HgaTime &t) {
    // Egy másodperc hozzáadása az időhöz, kezelve a naptári átlépéseket.
    if (++t.second < 60) {
        return;
    }
    // Ha a másodperc átlépte a 59-et, nullázzuk és folytatjuk a perc növelésével.
    t.second = 0;

    // Egy perc hozzáadása az időhöz, kezelve a naptári átlépéseket.
    if (++t.minute < 60) {
        return;
    }
    // Ha a perc átlépte a 59-et, nullázzuk és folytatjuk az óra növelésével.
    t.minute = 0;

    // Egy óra hozzáadása az időhöz, kezelve a naptári átlépéseket.
    if (++t.hour < 24) {
        return;
    }
    // Ha az óra átlépte a 23-at, nullázzuk és folytatjuk a nap növelésével.
    t.hour = 0;
    if (t.weekday >= 1 && t.weekday <= 7) {
        t.weekday = t.weekday % 7 + 1;
    }

    // Egy nap hozzáadása az időhöz, kezelve a hónap átlépését.
    if (++t.day <= hgaDaysInMonth(t.year, t.month)) {
        return;
    }
    // Ha a nap átlépte a hónap napjainak számát, nullázzuk és folytatjuk a hónap növelésével.
    t.day = 1;

    // Egy hónap hozzáadása az időhöz, kezelve az év átlépését.
    if (++t.month <= 12) {
        return;
    }
    // Ha a hónap átlépte a 12-t, nullázzuk és folytatjuk az év növelésével.
    t.month = 1;

    // Egy év hozzáadása az időhöz.
    ++t.year;
}

namespace {
/**
 * @brief Naptári számítással ellenőrzi a hónap utolsó vasárnapját.
 * @param time Az érvényes dátumot tartalmazó idő.
 * @return Igaz, ha a dátum az adott hónap utolsó vasárnapja.
 */
bool isLastSunday(const HgaTime &time) {
    if (time.day + 7U <= hgaDaysInMonth(time.year, time.month)) {
        return false;
    }
    constexpr uint8_t MONTH_OFFSETS[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    uint32_t year = time.year;
    if (time.month < 3U) {
        --year;
    }
    return (year + year / 4U - year / 100U + year / 400U + MONTH_OFFSETS[time.month - 1U] + time.day) % 7U == 0U;
}
} // namespace

/**
 * @brief Jelzi a jelenlegi európai szabály szerinti közelgő óraátállást.
 * @param time Az érvényes helyi dátum és idő.
 * @return Igaz az átállás előtti helyi órában.
 */
bool hgaEuropeanDstAnnounced(const HgaTime &time) {
    if ((time.month != 3U && time.month != 10U) || !isLastSunday(time)) {
        return false;
    }
    return (time.month == 3U && !time.summerTime && time.hour == 1U) ||
           (time.month == 10U && time.summerTime && time.hour == 2U);
}

/**
 * @brief Egy másodperccel lépteti a helyi időt az európai óraátállással.
 * @param[in,out] time Az érvényes helyi dátum és idő.
 */
void hgaAdvanceEuropeanSecond(HgaTime &time) {
    const bool transition = hgaEuropeanDstAnnounced(time) && time.minute == 59U && time.second == 59U;
    hgaAdvanceSecond(time);
    if (transition) {
        if (time.summerTime) {
            time.hour = 2U;
            time.summerTime = false;
        } else {
            time.hour = 3U;
            time.summerTime = true;
        }
    }
}
