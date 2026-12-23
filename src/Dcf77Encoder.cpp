/**
 * @file Dcf77Encoder.cpp
 * @brief A DCF77 BCD-adatmezőinek és páros paritásának előállítása.
 */
#include "Dcf77Encoder.h"

namespace {
/**
 * @brief BCD-számjegyet ír az adott kezdőbittől, legkisebb helyi értékkel előre.
 * @param bits A módosítandó 59 bites keret.
 * @param start Az első célbit indexe.
 * @param width A kiírandó bitek száma.
 * @param digit A kiírandó decimális számjegy.
 */
void writeDigit(uint8_t (&bits)[59], uint8_t start, uint8_t width, uint8_t digit) {
    for (uint8_t i = 0; i < width; ++i) {
        bits[start + i] = (digit >> i) & 1U;
    }
}

/**
 * @brief Kiszámítja az intervallumhoz tartozó páros paritás bitjét.
 * @param bits A vizsgált keret.
 * @param first Az első adatbit indexe, beleértve.
 * @param last Az utolsó adatbit indexe, beleértve.
 * @return A paritásbit, amellyel az egyesek száma páros lesz.
 */
uint8_t evenParity(const uint8_t (&bits)[59], uint8_t first, uint8_t last) {
    uint8_t parity = 0;
    for (uint8_t i = first; i <= last; ++i) {
        parity ^= bits[i];
    }
    return parity;
}

} // namespace

/**
 * @brief A következő perc helyi idejéből összeállítja a 0–58. DCF77-adatbitet.
 *
 * @param nextMinute A következő perc kezdete, érvényes dátummal és hétköznappal;
 *        másodperce és ezredmásodperce nulla legyen.
 * @param dstChangeAnnounced Igaz esetén beállítja az időszámítás-váltás A1 bitjét.
 * @param leapSecondAnnounced Igaz esetén beállítja a szökőmásodperc A2 bitjét.
 * @param[out] bits Az 59 elemű kimeneti bittömb; hibás bemenetnél változatlan.
 * @return A kódolás eredménye vagy az érvénytelen bemenet oka.
 */
Dcf77EncodeResult Dcf77Encoder::encode(const HgaTime &nextMinute, bool dstChangeAnnounced, bool leapSecondAnnounced, uint8_t (&bits)[59]) {

    // Érvényességi ellenőrzés
    if (nextMinute.year < 2000 || nextMinute.year > 2099 ||                   // Érvénytelen év
        nextMinute.month < 1 || nextMinute.month > 12 ||                      // Érvénytelen hónap
        nextMinute.day < 1 ||                                                 // Érvénytelen nap
        nextMinute.day > hgaDaysInMonth(nextMinute.year, nextMinute.month) || // Érvénytelen nap
        nextMinute.weekday < 1 || nextMinute.weekday > 7 ||                   // Érvénytelen hétköznap
        nextMinute.hour > 23 || nextMinute.minute > 59 ||                     // Érvénytelen óra vagy perc
        nextMinute.second != 0 || nextMinute.millisecond != 0) {              // Másodperc és ezredmásodperc nulla kell legyen

        return Dcf77EncodeResult::INVALID_TIME;
    }

    uint8_t frame[59] = {};

    frame[16] = dstChangeAnnounced;                   // Időszámítás-váltás A1 bit
    frame[17] = nextMinute.summerTime;                // Nyári idő A1 bit
    frame[18] = !nextMinute.summerTime;               // Téli idő A1 bit
    frame[19] = leapSecondAnnounced;                  // Szökőmásodperc A2 bit
    frame[20] = 1;                                    // Rögzített 1-es bit
    writeDigit(frame, 21, 4, nextMinute.minute % 10); // Perc egyesek
    writeDigit(frame, 25, 3, nextMinute.minute / 10); // Perc tízesek
    frame[28] = evenParity(frame, 21, 27);            // Perc paritás
    writeDigit(frame, 29, 4, nextMinute.hour % 10);   // Óra egyesek
    writeDigit(frame, 33, 2, nextMinute.hour / 10);   // Óra tízesek
    frame[35] = evenParity(frame, 29, 34);            // Óra paritás
    writeDigit(frame, 36, 4, nextMinute.day % 10);    // Nap egyesek
    writeDigit(frame, 40, 2, nextMinute.day / 10);    // Nap tízesek
    writeDigit(frame, 42, 3, nextMinute.weekday);     // Hétköznap
    writeDigit(frame, 45, 4, nextMinute.month % 10);  // Hónap egyesek
    writeDigit(frame, 49, 1, nextMinute.month / 10);  // Hónap tízesek
    const uint8_t year = nextMinute.year % 100;       // Év utolsó két számjegye
    writeDigit(frame, 50, 4, year % 10);              // Év egyesek
    writeDigit(frame, 54, 4, year / 10);              // Év tízesek
    frame[58] = evenParity(frame, 36, 57);            // Dátum paritás

    // Másodperc és ezredmásodperc nulla kell legyen, így nincs külön jelölés a frame-ben
    for (uint8_t i = 0; i < 59; ++i) {
        bits[i] = frame[i];
    }

    // A frame sikeresen elkészült, másodperc és ezredmásodperc nulla, így nincs további teendő
    return Dcf77EncodeResult::OK;
}
