/**
 * @file inter-core-memory.cpp
 * @brief A két mag közötti állapot- és parancsátadás megvalósítása.
 */
#include "inter-core-memory.h"

#include <pico/critical_section.h>

namespace {

// Lock a közös állapot védelmére
critical_section_t stateLock;

// A lock állapota
bool stateLockReady = false;

// Közös állapot a két mag között
DisplayState sharedState = {};

// Közös menüparancs a két mag között
MenuCommand sharedCommand = MenuCommand::NONE;
} // namespace

/**
 * @brief A core-0-on létrehozza a zárolást, és jelzi a kommunikáció indulását.
 */
void initializeInterCoreMemory() {
    critical_section_init(&stateLock);
    __atomic_store_n(&stateLockReady, true, __ATOMIC_RELEASE);
}

/**
 * @brief Ellenőrzi, hogy a közös állapot zárolása már használható-e.
 * @return Igaz, ha az inicializálás befejeződött.
 */
bool displayStateReady() { return __atomic_load_n(&stateLockReady, __ATOMIC_ACQUIRE); }

/**
 * @brief Zárolás mellett teljes állapotmásolatot tesz közzé.
 * @param state A core-0 által összeállított kijelzőállapot.
 */
void publishDisplayState(const DisplayState &state) {
    critical_section_enter_blocking(&stateLock);
    sharedState = state;
    critical_section_exit(&stateLock);
}

/**
 * @brief A mintavétel inicializálásának eredményét frissíti a közös állapotban.
 * @param samplingReady Igaz, ha a HGA-mintavételezés elindult.
 * @param settingsError Igaz, ha a menübeállítások kezelése hibát jelzett.
 * @param settingsPending Igaz, ha menübeállítás mentése várakozik.
 */
void publishDisplayInitialization(bool samplingReady, bool settingsError, bool settingsPending) {
    critical_section_enter_blocking(&stateLock);
    sharedState.samplingInitialized = true;
    sharedState.samplingReady = samplingReady;
    sharedState.settingsError = settingsError;
    sharedState.settingsPending = settingsPending;
    critical_section_exit(&stateLock);
}

/**
 * @brief Mintavételi hiba esetén frissíti a kijelzőhöz tartozó állapotmezőket.
 * @param state A DCF, a hangolástörlés és a beállítások friss értékei.
 */
void publishUnavailableDisplayState(const DisplayState &state) {
    critical_section_enter_blocking(&stateLock);
    sharedState.dcfEnabled = state.dcfEnabled;
    sharedState.dcfError = state.dcfError;
    sharedState.dcfInterval = state.dcfInterval;
    sharedState.tuningClearPending = state.tuningClearPending;
    sharedState.settingsError = state.settingsError;
    sharedState.settingsPending = state.settingsPending;
    sharedState.dcfStatus = state.dcfStatus;
    critical_section_exit(&stateLock);
}

/**
 * @brief Zárolás mellett másolatot készít a legutóbbi kijelzőállapotról.
 * @return A közzétett állapot pillanatképe.
 */
DisplayState readDisplayState() {
    critical_section_enter_blocking(&stateLock);
    const DisplayState state = sharedState;
    critical_section_exit(&stateLock);
    return state;
}

/**
 * @brief Elhelyez egy menüparancsot, ha nincs másik függő parancs.
 * @param command A core-0-nak küldendő menüparancs.
 */
void sendMenuCommand(MenuCommand command) {
    critical_section_enter_blocking(&stateLock);
    if (sharedCommand == MenuCommand::NONE) {
        sharedCommand = command;
    }
    critical_section_exit(&stateLock);
}

/**
 * @brief Átveszi és törli a legfeljebb egy függő menüparancsot.
 * @return Az átvett parancs, illetve NONE, ha nem volt parancs.
 */
MenuCommand takeMenuCommand() {
    critical_section_enter_blocking(&stateLock);
    const MenuCommand command = sharedCommand;
    sharedCommand = MenuCommand::NONE;
    critical_section_exit(&stateLock);
    return command;
}
