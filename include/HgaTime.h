/**
 * @file HgaTime.h
 * @brief HGA22 vevőhöz kapcsolódó idő és dátumtípusok és segédfüggvények.
 */
#pragma once

#include <stdint.h>

namespace HgaTime {

/** @brief Egy dekódolt helyi idő, dátum és hétköznap; a nyári idő jelzőjét is tárolja. */
struct Time {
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
inline bool leapYear(uint16_t year) { return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0); }

/**
 * @brief Visszaadja a hónap napjainak számát.
 *
 * @param year A vizsgált évszám.
 * @param month A hónap sorszáma, 1–12.
 * @return A napok száma, érvénytelen hónap esetén 0.
 */
uint8_t daysInMonth(uint16_t year, uint8_t month);

/**
 * @brief Ellenőrzi a támogatott helyi dátum és idő mezőinek tartományát.
 *
 * A 2000–2099 közötti éveket és a 0–7 közötti hétköznapot fogadja el;
 * a nulla hétköznap hiányzó adatot jelöl. A hétköznap és a dátum
 * összhangját, valamint a nyáriidő-jelzőt nem ellenőrzi.
 * @param time Az ellenőrizendő helyi dátum és idő.
 * @return Igaz, ha valamennyi mező a megengedett tartományban van.
 */
bool validTime(const Time &time);

/**
 * @brief Egy másodperccel növeli az időt, kezelve a naptári és hétköznap-átlépéseket.
 *
 * A bemenetnek érvényes dátumnak és időnek kell lennie. A nyári idő jelzőjét
 * nem módosítja, és a téli/nyári időszámítás közötti váltást nem számolja.
 *
 * @param[in,out] t A módosítandó idő és dátum.
 */
void advanceSecond(Time &t);

/**
 * @brief Jelzi a közép-európai időszámítás közelgő, egy órán belüli váltását.
 *
 * A jelenlegi európai szabályt és az érvényes helyi idő nyáriidő-jelzőjét használja.
 * @param time Az ellenőrizendő helyi dátum és idő.
 * @return Igaz az átállást közvetlenül megelőző helyi órában.
 */
bool europeanDstAnnounced(const Time &time);

/**
 * @brief A már elért órahatáron átállítja a közép-európai helyi időt.
 *
 * Csak a megfelelő óraátállási határon hívható, amikor az idő már elérte
 * a következő órát, de a nyáriidő-jelző még az előző állapotot mutatja.
 * @param[in,out] time Az átállítandó helyi idő.
 */
void applyEuropeanDstTransition(Time &time);

/**
 * @brief Egy másodperccel lépteti a helyi időt, kezelve az európai óraátállást.
 * @param[in,out] time Az érvényes helyi dátum és idő, amelyet módosít.
 */
void advanceEuropeanSecond(Time &time);

/**
 * @brief Egy perccel lépteti a helyi időt az európai óraátállással.
 *
 * A másodperc és az ezredmásodperc változatlan marad.
 * @param[in,out] time Az érvényes helyi dátum és idő, amelyet módosít.
 */
void advanceEuropeanMinute(Time &time);

} // namespace HgaTime
