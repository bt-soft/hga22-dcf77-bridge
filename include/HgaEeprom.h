/**
 * @file HgaEeprom.h
 * @brief A hangolás és a menü közös EEPROM-emulációs műveletei.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <EEPROM.h>

namespace HgaEeprom {
constexpr size_t SIZE = 4096U;       // A közösen használt emulált flash-szektor mérete.
constexpr uint8_t EMPTY_BYTE = 0xFFU; // A törölt flash bájtjainak értéke.

/**
 * @brief Kiszámítja az adatok CRC-8/ATM ellenőrzőbájtját.
 * @param data Az ellenőrizendő, legalább count bájtos tömb.
 * @param count Az ellenőrizendő bájtok száma.
 * @return Az adatokból képzett CRC-8 ellenőrzőérték.
 */
inline uint8_t crc8(const uint8_t *data, uint8_t count) {
    constexpr uint8_t POLYNOMIAL = 0x07U; // A CRC-8/ATM polinomja.
    constexpr uint8_t HIGH_BIT = 0x80U;   // A feldolgozandó legfelső bit.
    constexpr uint8_t BITS_PER_BYTE = 8U;
    uint8_t value = 0;
    for (uint8_t i = 0; i < count; ++i) {
        value ^= data[i];
        for (uint8_t bit = 0; bit < BITS_PER_BYTE; ++bit) {
            value = (value & HIGH_BIT) != 0
                        ? static_cast<uint8_t>((value << 1U) ^ POLYNOMIAL)
                        : static_cast<uint8_t>(value << 1U);
        }
    }
    return value;
}

/**
 * @brief Beolvassa az EEPROM-emuláció egy összefüggő tartományát.
 * @param offset A tartomány első bájtjának címe.
 * @param[out] data A legalább count bájt befogadására alkalmas kimeneti tömb.
 * @param count A beolvasandó bájtok száma.
 */
inline void read(uint16_t offset, uint8_t *data, uint8_t count) {
    for (uint8_t i = 0; i < count; ++i) {
        data[i] = EEPROM.read(offset + i);
    }
}

/**
 * @brief Beírja a bájtokat az EEPROM-emuláció pufferébe.
 * @param offset A tartomány első bájtjának címe.
 * @param data A legalább count bájtot tartalmazó bemeneti tömb.
 * @param count A beírandó bájtok száma.
 */
inline void write(uint16_t offset, const uint8_t *data, uint8_t count) {
    for (uint8_t i = 0; i < count; ++i) {
        EEPROM.write(offset + i, data[i]);
    }
}

/**
 * @brief Megállapítja, hogy egy rekord valamennyi bájtja törölt-e.
 * @param data Az ellenőrizendő, legalább count bájtos tömb.
 * @param count Az ellenőrizendő bájtok száma.
 * @return Igaz, ha valamennyi bájt törölt értékű.
 */
inline bool empty(const uint8_t *data, uint8_t count) {
    bool result = true;
    for (uint8_t i = 0; i < count; ++i) {
        result = result && data[i] == EMPTY_BYTE;
    }
    return result;
}

/**
 * @brief Tartósítja a puffert és újranyitja a visszaolvasáshoz.
 * @return Igaz, ha a tartósítás sikerült.
 */
inline bool commitAndReload() {
    const bool committed = EEPROM.commit();
    EEPROM.begin(SIZE);
    return committed;
}
} // namespace HgaEeprom
