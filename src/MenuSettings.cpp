/**
 * @file MenuSettings.cpp
 * @brief A menübeállítások verziózott flash-rekordja.
 */
#include "MenuSettings.h"

#include <EEPROM.h>

#include "HgaCalibration.h"

namespace {
constexpr uint8_t VERSION = 1;                 // A menürekord formátumának verziója.
constexpr uint8_t EMPTY_RECORD_BYTE = 0xFFU;   // A törölt flash bájtjainak értéke.
constexpr uint8_t RECORD_OFFSET = 16U;         // A hangolási rekord utáni, külön hely.
constexpr size_t EEPROM_SIZE = 4096U;          // A hangolással közös emulált flash-szektor mérete.
constexpr uint8_t CRC_POLYNOMIAL = 0x07U;      // A CRC-8/ATM polinomja.
constexpr uint8_t BITS_PER_BYTE = 8U;
static_assert(RECORD_OFFSET >= HgaCalibrationRecord::SIZE, "A menürekord nem fedheti a hangolást");
static_assert(RECORD_OFFSET + MenuSettingsRecord::SIZE <= EEPROM_SIZE, "A menürekord férjen az emulációba");

/**
 * @brief Megállapítja, hogy az időköz a menüben választható érték-e.
 * @param interval A várakozás percben.
 * @return Igaz, ha az időköz támogatott.
 */
bool validInterval(uint8_t interval) {
    return interval == MenuSettingsValues::INTERVAL_MIN ||
           interval == MenuSettingsValues::INTERVAL_SHORT ||
           interval == MenuSettingsValues::INTERVAL_DEFAULT ||
           interval == MenuSettingsValues::INTERVAL_LONG ||
           interval == MenuSettingsValues::INTERVAL_MAX;
}

/**
 * @brief Kiszámítja az adatrekord CRC-8 ellenőrzőbájtját.
 * @param data A rekord legalább SIZE bájtos tömbje.
 * @return A rekord első bájtjaiból képzett ellenőrzőérték.
 */
uint8_t checksum(const uint8_t *data) {
    uint8_t value = 0;
    for (uint8_t i = 0; i < MenuSettingsRecord::SIZE - 1U; ++i) {
        value ^= data[i];
        for (uint8_t bit = 0; bit < BITS_PER_BYTE; ++bit) {
            value = (value & 0x80U) != 0
                        ? static_cast<uint8_t>((value << 1U) ^ CRC_POLYNOMIAL)
                        : static_cast<uint8_t>(value << 1U);
        }
    }
    return value;
}

/**
 * @brief Kiolvassa és ellenőrzi az EEPROM-emuláció menürekordját.
 * @param[out] settings Az érvényes beállítások; más eredménynél változatlanok.
 * @return A tárolt rekord állapota.
 */
MenuSettingsResult readRecord(MenuSettingsValues &settings) {
    uint8_t data[MenuSettingsRecord::SIZE];
    for (uint8_t i = 0; i < MenuSettingsRecord::SIZE; ++i) {
        data[i] = EEPROM.read(RECORD_OFFSET + i);
    }
    return MenuSettingsRecord::decode(data, settings);
}
}

/**
 * @brief Létrehozza a menübeállítások ellenőrzőbájttal ellátott rekordját.
 * @param settings A tárolandó menübeállítások.
 * @param[out] data Legalább SIZE bájtos kimeneti tömb.
 */
void MenuSettingsRecord::encode(const MenuSettingsValues &settings, uint8_t *data) {
    // Azonosító, verzió, AGC, DCF, időköz és az ezeket védő CRC-8.
    data[0] = 'M';
    data[1] = 'S';
    data[2] = VERSION;
    data[3] = settings.agcEnabled ? 1U : 0U;
    data[4] = settings.dcfEnabled ? 1U : 0U;
    data[5] = settings.dcfInterval;
    data[6] = checksum(data);
}

/**
 * @brief Érvényesíti a rekord jelölését, ellenőrzőbájtját és mezőit.
 * @param data Legalább SIZE bájtos bemeneti rekord.
 * @param[out] settings A beállítások; csak érvényes rekord esetén változnak.
 * @return A rekord állapota.
 */
MenuSettingsResult MenuSettingsRecord::decode(const uint8_t *data, MenuSettingsValues &settings) {
    bool empty = true;
    for (uint8_t i = 0; i < SIZE; ++i) {
        empty = empty && data[i] == EMPTY_RECORD_BYTE;
    }
    if (empty) {
        return MenuSettingsResult::EMPTY;
    }
    if (data[0] != 'M' || data[1] != 'S' || data[2] != VERSION ||
        data[3] > 1U || data[4] > 1U || !validInterval(data[5]) ||
        data[6] != checksum(data)) {
        return MenuSettingsResult::INVALID;
    }
    settings = {data[3] != 0, data[4] != 0, data[5]};
    return MenuSettingsResult::VALID;
}

/**
 * @brief Inicializálja az EEPROM-emulációt, és beolvassa a menübeállításokat.
 * @param[out] settings Az érvényes tárolt beállítások; egyébként változatlanok.
 * @return Az olvasott rekord állapota.
 */
MenuSettingsResult MenuSettings::begin(MenuSettingsValues &settings) {
    EEPROM.begin(EEPROM_SIZE);
    return readRecord(settings);
}

/**
 * @brief Elmenti és a flash-ből visszaolvasva ellenőrzi a menübeállításokat.
 * @param settings A mentendő, támogatott beállítások.
 * @return Igaz, ha a tartósan tárolt beállítások megegyeznek.
 */
bool MenuSettings::save(const MenuSettingsValues &settings) {
    if (!validInterval(settings.dcfInterval)) {
        return false;
    }
    uint8_t data[MenuSettingsRecord::SIZE];
    MenuSettingsRecord::encode(settings, data);
    for (uint8_t i = 0; i < MenuSettingsRecord::SIZE; ++i) {
        EEPROM.write(RECORD_OFFSET + i, data[i]);
    }
    const bool committed = EEPROM.commit();
    EEPROM.begin(EEPROM_SIZE);
    MenuSettingsValues stored = {};
    return committed && readRecord(stored) == MenuSettingsResult::VALID &&
           stored.agcEnabled == settings.agcEnabled &&
           stored.dcfEnabled == settings.dcfEnabled &&
           stored.dcfInterval == settings.dcfInterval;
}
