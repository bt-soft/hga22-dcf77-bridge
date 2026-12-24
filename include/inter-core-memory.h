/**
 * @file inter-core-memory.h
 * @brief A két mag közötti, zárolt állapot- és parancsátadás.
 *
 * A hozzáférési függvények az inicializálás befejezése után hívhatók;
 * a készültség a displayStateReady() függvénnyel ellenőrizhető.
 */
#pragma once

#include "Dcf77Status.h"
#include "HgaTime.h"

/**
 * @brief A vevő (core 0) által közzétett, a kijelző számára szükséges pillanatkép.
 */
struct DisplayState {
    HgaTime::Time time;       // Az utolsó ellenőrzött idő.
    bool timeValid;     // Az idő érvényes?
    bool timeConfirmed; // Az idő megerősített?
    bool synchronized;  // Az óra szinkronban van?

    bool carrier;             // A vivőjel jelen van?
    bool samplingInitialized; // A mintavétel inicializálva van?
    bool samplingReady;       // A mintavétel készen áll?
    bool calibrationError;    // Kalibrációs hiba történt?

    bool settingsError;   // Beállítási hiba történt?
    bool settingsPending; // Beállítás mentése függőben van?

    bool supplyAttempted; // A feszültségmérés volt már?
    bool supplyValid;     // A feszültségmérés érvényes?

    bool snrValid;      // Az SNR érték érvényes?
    int8_t snrDb;       // Az SNR érték dB-ben.
    uint8_t gain;       // Az erősítés értéke.
    uint16_t frequency; // A vételi frekvencia.
    uint32_t overflows; // A túlcsordulások száma.
    uint32_t supplyMv;  // A tápfeszültség millivoltban.

    bool agcEnabled; // Az automatikus erősítés engedélyezve van?

    bool dcfEnabled;         // A DCF77 engedélyezve van?
    bool dcfError;           // DCF77 hiba történt?
    bool dcfFreshTime;       // A DCF77 idő friss?
    bool tuningClearPending; // A hangolás törlése függőben van?
    uint8_t dcfInterval;     // A DCF77 intervallum.
    uint16_t dcfProgress;    // A DCF77 vétel előrehaladása.
    Dcf77Status dcfStatus;   // A DCF77 állapota.
};

/** @brief A kijelzőről a vevőnek küldhető felhasználói parancs. */
enum class MenuCommand : uint8_t { NONE, AGC, DCF, INTERVAL, CLEAR_TUNING };

/**
 * @brief Inicializálja a közös állapot és parancs zárolását a 0. magon.
 *
 * A függvény egyszer, a másik mag kommunikációjának engedélyezése előtt
 * hívható. A készültséget csak a zárolás létrehozása után teszi közzé.
 */
void initializeInterCoreMemory();

/**
 * @brief Jelzi, hogy a két mag közötti állapotátadás inicializálása befejeződött.
 * @return Igaz, ha az állapot és a parancs már biztonságosan elérhető.
 */
bool displayStateReady();

/**
 * @brief Zárolás mellett teljes egészében közzéteszi a kijelző állapotát.
 * @param state A 0. mag által összeállított teljes állapotmásolat.
 */
void publishDisplayState(const DisplayState &state);

/**
 * @brief Zárolás mellett közzéteszi a mintavétel inicializálásának eredményét.
 *
 * A mintavételt inicializáltnak jelöli, a többi állapotmezőt változatlanul hagyja.
 * @param samplingReady Igaz, ha a HGA-mintavételezés elindult.
 * @param settingsError Igaz, ha a menübeállítások olvasása vagy mentése hibás.
 * @param settingsPending Igaz, ha menübeállítás mentése várakozik.
 */
void publishDisplayInitialization(bool samplingReady, bool settingsError, bool settingsPending);

/**
 * @brief Mintavételi hiba esetén zárolva frissíti a kijelző érintett mezőit.
 *
 * Csak a DCF, a hangolástörlés és a beállítások állapotát veszi át;
 * a többi mezőt változatlanul hagyja.
 * @param state Az átveendő mezőket tartalmazó részleges állapotmásolat.
 */
void publishUnavailableDisplayState(const DisplayState &state);

/**
 * @brief Zárolás mellett pillanatképet készít a vevő legutóbbi állapotáról.
 *
 * Csak az állapotátadás inicializálása után hívható.
 * @return A legutóbb közzétett állapot másolata.
 */
DisplayState readDisplayState();

/**
 * @brief Egy parancsot továbbít a vevőnek, ha nincs másik függő parancs.
 *
 * Foglalt parancshelynél az új parancs nem kerül átadásra.
 * @param command A végrehajtandó menüparancs.
 */
void sendMenuCommand(MenuCommand command);

/**
 * @brief Zárolás mellett átveszi és törli a legfeljebb egy függő menüparancsot.
 * @return Az átvett parancs, vagy NONE, ha nem volt függő parancs.
 */
MenuCommand takeMenuCommand();
