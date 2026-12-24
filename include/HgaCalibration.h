/**
 * @file HgaCalibration.h
 * @brief A hangolási frekvencia ellenőrzött flash-rekordja.
 */
#pragma once

#include <stdint.h>

/**
 * @brief A flash-ben talált hangolási rekord állapota.
 */
enum class HgaCalibrationResult : uint8_t {
    EMPTY,   // Még nincs mentett rekord.
    VALID,   // Érvényes rekord található.
    INVALID  // A rekord sérült vagy nem támogatott.
};

/**
 * @brief A hatbájtos, verziózott hangolási rekord kódolása.
 */
class HgaCalibrationRecord {
  public:
    static constexpr uint8_t SIZE = 6;
    static constexpr uint16_t MIN_FREQUENCY_HZ = 1200U; // A tárolható alsó frekvencia minimuma.
    static constexpr uint16_t MAX_FREQUENCY_HZ = 3000U; // A tárolható alsó frekvencia maximuma.

    /**
     * @brief Ellenőrzi a tárolható és betölthető hangolási frekvenciát.
     * @param frequency Az alsó célfrekvencia hertzben.
     * @return Igaz, ha a frekvencia a támogatott tartományban van.
     */
    static bool validFrequency(uint16_t frequency) {
        return frequency >= MIN_FREQUENCY_HZ && frequency <= MAX_FREQUENCY_HZ;
    }

    /**
     * @brief Létrehozza az adott frekvenciához tartozó rekordot.
     * @param frequency Az alsó hang frekvenciája hertzben.
     * @param[out] data Legalább SIZE bájtos kimeneti tömb.
     */
    static void encode(uint16_t frequency, uint8_t *data);

    /**
     * @brief Ellenőrzi a rekordot és kiolvassa a mentett frekvenciát.
     * @param data Legalább SIZE bájtos bemeneti tömb.
     * @param[out] frequency A frekvencia; csak érvényes rekord esetén módosul.
     * @return Az üres, érvényes vagy sérült rekord állapota.
     */
    static HgaCalibrationResult decode(const uint8_t *data, uint16_t &frequency);
};

/**
 * @brief A Pico EEPROM-emulációjában tárolt hangolás kezelése.
 *
 * A mentés flash-t töröl és ír, ezért csak a másik magot kezelő Arduino-Pico
 * környezetben, a HGA-mintavételezés biztonságos szüneteltetése után hívható.
 */
class HgaCalibration {
  public:
    /**
     * @brief Inicializálja a tárat és kiolvassa a mentett rekordot.
     * @param[out] frequency A frekvencia; csak érvényes rekordnál módosul.
     * @return A beolvasott rekord állapota.
     */
    static HgaCalibrationResult begin(uint16_t &frequency);

    /**
     * @brief Megőrzi és a flash-ből visszaolvasva ellenőrzi a frekvenciát.
     * @param frequency A mentendő, érvényes alsó frekvencia hertzben.
     * @return Igaz, ha a visszaolvasott rekord megfelel a kérésnek.
     */
    static bool save(uint16_t frequency);

    /**
     * @brief Törli a hangolási rekordot és visszaolvasással ellenőrzi a törlést.
     * @return Igaz, ha a rekord tartósan üres.
     */
    static bool clear();
};
