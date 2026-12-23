/**
 * @file HgaCalibration.cpp
 * @brief A megerősített hangolás flash-alapú tárolása.
 */
#include "HgaCalibration.h"

#include <EEPROM.h>

namespace {
constexpr uint8_t VERSION = 1;
constexpr size_t EEPROM_SIZE = 4096;
constexpr uint8_t EMPTY_RECORD_BYTE = 0xFFU; // A törölt flash-rekord bájtonkénti értéke.

/**
 * @brief Egyszerű ellenőrzőértéket számol a frekvenciarekordhoz.
 * @param frequency A tárolandó alsó frekvencia hertzben.
 * @return A rekordon tárolandó ellenőrzőbájt.
 */
uint8_t checksum(uint16_t frequency) { return static_cast<uint8_t>(0xA5U ^ VERSION ^ frequency ^ (frequency >> 8)); }

/**
 * @brief Az EEPROM-emuláció pufferéből ellenőrzött rekordot olvas.
 * @param[out] frequency A megtalált frekvencia, csak érvényes rekordnál.
 * @return A rekord állapota.
 */
HgaCalibrationResult readRecord(uint16_t &frequency) {
    uint8_t data[HgaCalibrationRecord::SIZE];
    for (uint8_t i = 0; i < HgaCalibrationRecord::SIZE; ++i) {
        data[i] = EEPROM.read(i);
    }
    return HgaCalibrationRecord::decode(data, frequency);
}
} // namespace

/**
 * @brief Hatbájtos, verziózott hangolási rekordot készít ellenőrzőbájttal.
 *
 * A frekvencia érvényességi tartományát ez a metódus nem ellenőrzi;
 * a rekordot visszaolvasó decode végzi el az ellenőrzést.
 * @param frequency A rekordban tárolandó alsó frekvencia hertzben.
 * @param[out] data Legalább SIZE bájtos, írható kimeneti tömb.
 */
void HgaCalibrationRecord::encode(uint16_t frequency, uint8_t *data) {
    data[0] = 'H';
    data[1] = 'G';
    data[2] = VERSION;
    data[3] = static_cast<uint8_t>(frequency);
    data[4] = static_cast<uint8_t>(frequency >> 8);
    data[5] = checksum(frequency);
}

/**
 * @brief Ellenőrzi a rekord jelölését, verzióját, frekvenciáját és ellenőrzőbájtját.
 * @param data Legalább SIZE bájtos bemeneti rekord.
 * @param[out] frequency A kiolvasott alsó frekvencia hertzben; csak érvényes rekordnál módosul.
 * @return Az üres, érvényes vagy sérült rekord állapota.
 */
HgaCalibrationResult HgaCalibrationRecord::decode(const uint8_t *data, uint16_t &frequency) {
    bool empty = true;
    for (uint8_t i = 0; i < SIZE; ++i) {
        empty = empty && data[i] == EMPTY_RECORD_BYTE;
    }
    if (empty) {
        return HgaCalibrationResult::EMPTY;
    }
    const uint16_t candidate = static_cast<uint16_t>(data[3]) | (static_cast<uint16_t>(data[4]) << 8);
    if (data[0] != 'H' || data[1] != 'G' || data[2] != VERSION || candidate < 1200U || candidate > 3000U || data[5] != checksum(candidate)) {
        return HgaCalibrationResult::INVALID;
    }
    frequency = candidate;
    return HgaCalibrationResult::VALID;
}

/**
 * @brief Inicializálja az EEPROM-emulációt, és ellenőrzi a mentett hangolást.
 * @param[out] frequency A betöltött alsó frekvencia hertzben; csak érvényes rekordnál módosul.
 * @return Az olvasott rekord állapota.
 */
HgaCalibrationResult HgaCalibration::begin(uint16_t &frequency) {
    EEPROM.begin(EEPROM_SIZE);
    return readRecord(frequency);
}

/**
 * @brief A frekvenciát flash-be menti, majd a visszaolvasott rekorddal ellenőrzi.
 *
 * A hívó feladata a HGA-mintavételezés biztonságos szüneteltetése a mentés előtt.
 * @param frequency A mentendő alsó frekvencia hertzben, 1200 és 3000 között.
 * @return Igaz, ha az írás sikerült és a visszaolvasott rekord megegyezik.
 */
bool HgaCalibration::save(uint16_t frequency) {

    // Ellenőrizzük, hogy a frekvencia a megengedett tartományban van-e.
    if (frequency < 1200U || frequency > 3000U) {
        return false;
    }
    uint8_t data[HgaCalibrationRecord::SIZE];
    HgaCalibrationRecord::encode(frequency, data);
    for (uint8_t i = 0; i < HgaCalibrationRecord::SIZE; ++i) {
        EEPROM.write(i, data[i]);
    }
    const bool committed = EEPROM.commit();
    EEPROM.begin(EEPROM_SIZE);
    uint16_t stored = 0;
    return committed && readRecord(stored) == HgaCalibrationResult::VALID && stored == frequency;
}

/**
 * @brief Törli a hangolási rekordot és visszaolvasással ellenőrzi az eredményt.
 *
 * A hívó gondoskodik a mintavételezés biztonságos szüneteltetéséről;
 * a művelet a többi EEPROM-adatot változatlanul hagyja.
 * @return Igaz, ha a flash-írás sikerült és a rekord utána üres.
 */
bool HgaCalibration::clear() {
    for (uint8_t i = 0; i < HgaCalibrationRecord::SIZE; ++i) {
        EEPROM.write(i, EMPTY_RECORD_BYTE);
    }
    const bool committed = EEPROM.commit();
    EEPROM.begin(EEPROM_SIZE);
    uint16_t frequency = 0;
    return committed && readRecord(frequency) == HgaCalibrationResult::EMPTY;
}
