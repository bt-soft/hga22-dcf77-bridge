/**
 * @file HgaSerialDecoder.cpp
 * @brief HGA soros dekóder.
 */
#include "HgaSerialDecoder.h"

/**
 * @brief A dekóder állapotának visszaállítása.
 */
void HgaSerialDecoder::reset() {
    state_ = 0;
    previous_ = false;
    wait_ = 0;
}

/**
 * @brief Bitfolyam feldolgozása és bájt dekódolása.
 *
 * @param bit Az aktuális frekvenciadöntés: igaz a felső, hamis az alsó hangnál.
 * @param[out] out Az elkészült bájt; csak sikeres dekódoláskor módosul.
 * @return Igaz, ha érvényes paritású és stopbitű bájt készült el.
 */
bool HgaSerialDecoder::push(bool bit, uint8_t &out) {

    // Startbit keresése
    if (state_ == 0) {

        // Startbit feltétele: előző bit magas, aktuális bit alacsony
        if (previous_ && !bit) {
            state_ = 1;
            wait_ = earlySampling_ ? 1 : 2;
        }
        previous_ = bit;
        return false;
    }

    previous_ = bit;
    if (--wait_ != 0) {
        return false;
    }
    wait_ = 4;

    // Startbit ellenőrzése és az adatbitek előkészítése
    if (state_ == 1) {
        if (bit) {
            state_ = 0;
        } else {
            value_ = 0;
            parity_ = 0;
            state_ = 2;
        }

    } else if (state_ <= 9) { // Adatbitek feldolgozása
        if (bit) {
            value_ |= 1U << (state_ - 2);
            parity_ ^= 1;
        }
        ++state_;

    } else if (state_ == 10) { // Paritásbit feldolgozása
        parity_ ^= bit ? 1 : 0;
        state_ = 11;

    } else { // Stopbit ellenőrzése
        state_ = 0;
        if (bit && parity_ == 0) {
            out = value_;
            return true;
        }
    }
    return false;
}
