/**
 * @file HgaTime.h
 * @brief HGA22 vevőhöz kapcsolódó idő és dátumtípusok és segédfüggvények.
 */
#pragma once

#include <stdint.h>

/** @brief Egy dekódolt helyi idő, dátum és hétköznap; a nyári idő jelzőjét is tárolja. */
struct HgaTime {
    uint16_t year;        // Teljes évszám.
    uint16_t millisecond; // A másodpercen belüli ezredmásodperc.
    uint8_t month;        // Hónap, 1–12.
    uint8_t day;          // A hónap napja, 1-től.
    uint8_t weekday;      // A hét napja: 1 = hétfő, 7 = vasárnap; 0 = nincs megadva.
    uint8_t hour;         // Óra, 0–23.
    uint8_t minute;       // Perc, 0–59.
    uint8_t second;       // Másodperc, 0–59.
    bool summerTime;      // A vett távirat nyári idő jelzőbitje.
};

/**
 * @brief Megállapítja, hogy egy év szökőév-e a Gergely-naptár szerint.
 * @param year A vizsgált teljes évszám.
 * @return Igaz, ha az év szökőév.
 */
inline bool hgaLeapYear(uint16_t year) { return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0); }

/**
 * @brief Visszaadja a hónap napjainak számát.
 *
 * @param year A vizsgált évszám.
 * @param month A hónap sorszáma, 1–12.
 * @return A napok száma, érvénytelen hónap esetén 0.
 */
uint8_t hgaDaysInMonth(uint16_t year, uint8_t month);

/**
 * @brief Egy másodperccel növeli az időt, kezelve a naptári és hétköznap-átlépéseket.
 *
 * A bemenetnek érvényes dátumnak és időnek kell lennie. A nyári idő jelzőjét
 * nem módosítja, és a téli/nyári időszámítás közötti váltást nem számolja.
 *
 * @param[in,out] t A módosítandó idő és dátum.
 */
void hgaAdvanceSecond(HgaTime &t);

/**
 * @brief Jelzi a közép-európai időszámítás közelgő, egy órán belüli váltását.
 *
 * A jelenlegi európai szabályt és az érvényes helyi idő nyáriidő-jelzőjét használja.
 * @param time Az ellenőrizendő helyi dátum és idő.
 * @return Igaz az átállást közvetlenül megelőző helyi órában.
 */
bool hgaEuropeanDstAnnounced(const HgaTime &time);

/**
 * @brief Egy másodperccel lépteti a helyi időt, kezelve az európai óraátállást.
 * @param[in,out] time Az érvényes helyi dátum és idő, amelyet módosít.
 */
void hgaAdvanceEuropeanSecond(HgaTime &time);
