/**
 * @file HgaCalibration.cpp
 * @brief A megerősített hangolás flash-alapú tárolása.
 */
#include "HgaCalibration.h"

#include "HgaEeprom.h"

namespace {
constexpr uint8_t VERSION = 2; // CRC-8-at használó hangolási rekord.
constexpr uint8_t RECORD_OFFSET = 0U; // A hangolási rekord kezdete.

/**
 * @brief Az EEPROM-emuláció pufferéből ellenőrzött rekordot olvas.
 * @param[out] frequency A megtalált frekvencia, csak érvényes rekordnál.
 * @return A rekord állapota.
 */
HgaCalibrationResult readRecord(uint16_t &frequency) {
    uint8_t data[HgaCalibrationRecord::SIZE];
    HgaEeprom::read(RECORD_OFFSET, data, HgaCalibrationRecord::SIZE);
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
    data[SIZE - 1U] = HgaEeprom::crc8(data, SIZE - 1U);
}

/**
 * @brief Ellenőrzi a rekord jelölését, verzióját, frekvenciáját és ellenőrzőbájtját.
 * @param data Legalább SIZE bájtos bemeneti rekord.
 * @param[out] frequency A kiolvasott alsó frekvencia hertzben; csak érvényes rekordnál módosul.
 * @return Az üres, érvényes vagy sérült rekord állapota.
 */
HgaCalibrationResult HgaCalibrationRecord::decode(const uint8_t *data, uint16_t &frequency) {
    if (HgaEeprom::empty(data, SIZE)) {
        return HgaCalibrationResult::EMPTY;
    }
    const uint16_t candidate = static_cast<uint16_t>(data[3]) | (static_cast<uint16_t>(data[4]) << 8);
    if (data[0] != 'H' || data[1] != 'G' || data[2] != VERSION ||
        !validFrequency(candidate) || data[SIZE - 1U] != HgaEeprom::crc8(data, SIZE - 1U)) {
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
    EEPROM.begin(HgaEeprom::SIZE);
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
    if (!HgaCalibrationRecord::validFrequency(frequency)) {
        return false;
    }
    uint8_t data[HgaCalibrationRecord::SIZE];
    HgaCalibrationRecord::encode(frequency, data);
    HgaEeprom::write(RECORD_OFFSET, data, HgaCalibrationRecord::SIZE);
    const bool committed = HgaEeprom::commitAndReload();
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
        EEPROM.write(RECORD_OFFSET + i, HgaEeprom::EMPTY_BYTE);
    }
    const bool committed = HgaEeprom::commitAndReload();
    uint16_t frequency = 0;
    return committed && readRecord(frequency) == HgaCalibrationResult::EMPTY;
}
