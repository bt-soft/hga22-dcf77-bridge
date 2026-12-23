/**
 * @file MenuSettings.h
 * @brief A menübeállítások ellenőrzött PICO EEPROM-emulációs tárolása.
 */
#pragma once

#include <stdint.h>

/**
 * @brief A menüben tartósan beállítható értékek.
 */
struct MenuSettingsValues {
    static constexpr uint8_t INTERVAL_MIN = 5;      // A legrövidebb várakozás percben.
    static constexpr uint8_t INTERVAL_SHORT = 10;   // Rövid várakozás percben.
    static constexpr uint8_t INTERVAL_DEFAULT = 15; // Alapértelmezett várakozás percben.
    static constexpr uint8_t INTERVAL_LONG = 30;    // Hosszú várakozás percben.
    static constexpr uint8_t INTERVAL_MAX = 60;     // A leghosszabb várakozás percben.

    bool agcEnabled;     // Az automatikus erősítésszabályozás beállítása.
    bool dcfEnabled;     // A DCF-adás felhasználói engedélyezése.
    uint8_t dcfInterval; // Az adás utáni várakozás percben.
};

/**
 * @brief A tárolt menürekord olvasásának eredménye.
 */
enum class MenuSettingsResult : uint8_t {
    EMPTY,  // Még nincs tárolt beállítás.
    VALID,  // A rekord érvényes.
    INVALID // A rekord sérült vagy nem támogatott.
};

/**
 * @brief A menübeállítások verziózott és ellenőrzőbájttal ellátott rekordja.
 */
class MenuSettingsRecord {
  public:
    static constexpr uint8_t SIZE = 7; // A tárolt rekord hossza bájtban.

    /**
     * @brief Létrehozza a menübeállítások rekordját.
     * @param settings A tárolandó menübeállítások.
     * @param[out] data Legalább SIZE bájtos, írható kimeneti tömb.
     */
    static void encode(const MenuSettingsValues &settings, uint8_t *data);

    /**
     * @brief Ellenőrzi a rekordot és kiolvassa az érvényes beállításokat.
     * @param data Legalább SIZE bájtos bemeneti rekord.
     * @param[out] settings A kiolvasott beállítások; csak érvényes rekordnál módosulnak.
     * @return Az üres, érvényes vagy sérült rekord állapota.
     */
    static MenuSettingsResult decode(const uint8_t *data, MenuSettingsValues &settings);
};

/**
 * @brief A menürekord kezelése a hangolással közös EEPROM-emulációban.
 *
 * A flash írása előtt a hívónak le kell állítania a mintavételezést, és
 * gondoskodnia kell arról, hogy a DCF-adás ne legyen aktív vagy előkészítve.
 */
class MenuSettings {
  public:
    /**
     * @brief Inicializálja az emulációt, és beolvassa a menürekordot.
     * @param[out] settings Az érvényes tárolt beállítások; más esetben változatlanok.
     * @return A beolvasott rekord állapota.
     */
    static MenuSettingsResult begin(MenuSettingsValues &settings);

    /**
     * @brief Flash-be menti, majd a flash-ből visszaolvasva ellenőrzi a beállításokat.
     * @param settings Az ellenőrizhető, támogatott menübeállítások.
     * @return Igaz, ha a rekord tartósan megegyezik a kéréssel.
     */
    static bool save(const MenuSettingsValues &settings);
};
