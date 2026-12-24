/**
 * @file Dcf77Encoder.h
 * @brief A DCF77 időkeret hardverfüggetlen összeállítása.
 */
#pragma once

#include <stdint.h>

#include "HgaTime.h"

/**
 * @brief A DCF77-keret létrehozásának eredménye.
 */
enum class Dcf77EncodeResult : uint8_t {
    OK,          // A keret elkészült.
    INVALID_TIME // A megadott dátum, idő vagy hétköznap érvénytelen.
};

/**
 * @brief A következő perc helyi idejéből 59 DCF77-adatbitet állít elő.
 *
 * A kódoló nem ellenőrzi a forrás megbízhatóságát, nem számít téli–nyári
 * átállást, nem ütemez impulzust, és nem vezérel hardvert. Ezek a hívó
 * feladatai. Az 1–15. bitet nullára állítja, ezért a külső riasztási,
 * időjárási és adóüzemi információkat nem továbbítja.
 */
class Dcf77Encoder {
  public:
    /**
     * @brief Összeállítja a 0–58. másodpercben átviendő adatbiteket.
     *
     * A megadott idő a keret lezárását követő perc kezdete, nem az aktuálisan
     * sugárzott perc ideje. Az időzóna- és szökőmásodperc-előjelzést a hívónak
     * megbízható forrásból kell meghatároznia. Az esetleges szökőmásodperc
     * tényleges impulzuskezelése nem része ennek a függvénynek.
     *
     * @param nextMinute A következő perc helyi ideje; a másodperc és az
     *        ezredmásodperc nulla, az év 2000–2099, a HGA22-től kapott
     *        hétköznap pedig 1–7 legyen. A hétköznapot a kódoló nem számolja újra.
     * @param dstChangeAnnounced Igaz, ha az aktuális adási percben a DCF77 A1
     *        bitjével időszámítás-váltást kell előjelezni.
     * @param leapSecondAnnounced Igaz, ha az aktuális adási percben a DCF77 A2
     *        bitjével szökőmásodpercet kell előjelezni.
     * @param[out] bits Az elkészült bitek; hiba esetén változatlan marad.
     * @return Az eredmény vagy a bemeneti érvénytelenség oka.
     */
    static Dcf77EncodeResult encode(const HgaTime::Time &nextMinute, bool dstChangeAnnounced, bool leapSecondAnnounced, uint8_t (&bits)[59]);
};
