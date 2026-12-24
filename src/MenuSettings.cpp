/**
 * @file MenuSettings.cpp
 * @brief A menübeállítások verziózott flash-rekordja.
 */
#include "MenuSettings.h"

#include "HgaCalibration.h"
#include "HgaEeprom.h"

namespace {
constexpr uint8_t VERSION = 1;                 // A menürekord formátumának verziója.
constexpr uint8_t RECORD_OFFSET = 16U;         // A hangolási rekord utáni, külön hely.
static_assert(RECORD_OFFSET >= HgaCalibrationRecord::SIZE, "A menürekord nem fedheti a hangolást");
static_assert(RECORD_OFFSET + MenuSettingsRecord::SIZE <= HgaEeprom::SIZE, "A menürekord férjen az emulációba");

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
 * @brief Kiolvassa és ellenőrzi az EEPROM-emuláció menürekordját.
 * @param[out] settings Az érvényes beállítások; más eredménynél változatlanok.
 * @return A tárolt rekord állapota.
 */
MenuSettingsResult readRecord(MenuSettingsValues &settings) {
    uint8_t data[MenuSettingsRecord::SIZE];
    HgaEeprom::read(RECORD_OFFSET, data, MenuSettingsRecord::SIZE);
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
    data[SIZE - 1U] = HgaEeprom::crc8(data, SIZE - 1U);
}

/**
 * @brief Érvényesíti a rekord jelölését, ellenőrzőbájtját és mezőit.
 * @param data Legalább SIZE bájtos bemeneti rekord.
 * @param[out] settings A beállítások; csak érvényes rekord esetén változnak.
 * @return A rekord állapota.
 */
MenuSettingsResult MenuSettingsRecord::decode(const uint8_t *data, MenuSettingsValues &settings) {
    if (HgaEeprom::empty(data, SIZE)) {
        return MenuSettingsResult::EMPTY;
    }
    if (data[0] != 'M' || data[1] != 'S' || data[2] != VERSION ||
        data[3] > 1U || data[4] > 1U || !validInterval(data[5]) ||
        data[SIZE - 1U] != HgaEeprom::crc8(data, SIZE - 1U)) {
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
    EEPROM.begin(HgaEeprom::SIZE);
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
    HgaEeprom::write(RECORD_OFFSET, data, MenuSettingsRecord::SIZE);
    const bool committed = HgaEeprom::commitAndReload();
    MenuSettingsValues stored = {};
    return committed && readRecord(stored) == MenuSettingsResult::VALID &&
           stored.agcEnabled == settings.agcEnabled &&
           stored.dcfEnabled == settings.dcfEnabled &&
           stored.dcfInterval == settings.dcfInterval;
}
