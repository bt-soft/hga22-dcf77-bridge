/**
 * @file Dcf77Schedule.cpp
 * @brief A HGA22-időből DCF77-perckereteket állít elő.
 */
#include "Dcf77Schedule.h"
#include "Dcf77Encoder.h"

/**
 * @brief Öt egymást követő DCF77-perchez elkészíti az adatkereteket.
 *
 * A HGA22-től kapott időt percenként továbbfuttatja, és az így kapott
 * hétköznapot, valamint nyáriidő-jelzőt kódolja. Óraátállást és
 * szökőmásodpercet nem jelez előre, és ezek miatt nem tilt le adást.
 * @param start Az első adási perc érvényes helyi kezdete, nulla másodperccel.
 * @param[out] frames Az öt perc 59-59 adatbitje; hibánál nem használható.
 * @return Igaz, ha a kezdőidő és az összes következő perc kódolható.
 */
bool Dcf77Schedule::prepare(const HgaTime &start, uint8_t (&frames)[MINUTES][FRAME_BITS]) {

    // Az első perc kódolása
    if (Dcf77Encoder::encode(start, false, false, frames[0]) != Dcf77EncodeResult::OK) {
        return false;
    }

    HgaTime current = start;
    for (uint8_t minute = 0; minute < MINUTES; ++minute) {
        HgaTime next = current;
        for (uint8_t second = 0; second < SECONDS_PER_MINUTE; ++second) {
            hgaAdvanceSecond(next);
        }
        if (Dcf77Encoder::encode(next, false, false, frames[minute]) != Dcf77EncodeResult::OK) {
            return false;
        }
        current = next;
    }
    return true;
}
