/**
 * @file HgaDecoder.cpp
 * @brief A soros EFR dekóderek és a táviratellenőrző kezelése.
 */
#include "HgaDecoder.h"

/**
 * @brief Egy bitdöntést soros bájttá és lehetőség szerint EFR-távirattá dolgoz fel.
 * @param bit Az aktuális soros bitdöntés.
 * @param[out] time A dekódolt idő; csak érvényes időtávirat esetén módosul.
 * @param now A feldolgozás monoton időpontja milliszekundumban.
 * @return A feldolgozás eredménye: nincs esemény, idő, körözvénycím vagy körözvény.
 */
HgaDecodeResult HgaDecoder::push(bool bit, HgaTime::Time &time, uint32_t now) {
    uint8_t byteValue = 0;

    // A soros bájt értékét a soros dekóder tölti fel.
    if (!serial_.push(bit, byteValue)) {
        return HgaDecodeResult::NONE;
    }

    // Ha a soros bájt elkészült, továbbítjuk a parsernek.
    if (parser_.push(byteValue, time, now)) {
        return HgaDecodeResult::TIME;
    }
    // Ellenőrizzük, hogy van-e kész körözvény vagy körözvénycím.
    if (parser_.broadcastReady()) {
        return HgaDecodeResult::BROADCAST;
    }
    // Ellenőrizzük, hogy van-e kész körözvénycím.
    if (parser_.broadcastAddressReady()) {
        return HgaDecodeResult::BROADCAST_ADDRESS;
    }

    // Ha egyik feltétel sem teljesült, nincs esemény.
    return HgaDecodeResult::NONE;
}
