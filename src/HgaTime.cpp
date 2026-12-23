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
