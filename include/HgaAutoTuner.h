#pragma once
/**
 * @file HgaAutoTuner.h
 *
 * @brief Az automatikus Goertzel hangolás kezelése, az eltérő Pico keverőfrekvenciák okozta hasznos jel frekvenciák azonosítása és a legesélyesebb alapfrekvencia kiválasztása.
 *
 */

#include <stdint.h>

#include "HgaGoertzel.h"
#include "defines.h"

#define HGA_TUNER_MIN_FREQUENCY 1200U      // A minimum frekvencia Hz-ben
#define HGA_TUNER_FREQUENCY_STEP 50U       // A frekvencia lépésköz Hz-ben
#define HGA_TUNER_BIN_COUNT 37             // A bin-ek száma a pásztázáshoz
#define HGA_TUNER_SWEEP_COUNT 4            // Ennyi teljes pásztázás minimumát vesszük
#define HGA_TUNER_TRIAL_TIMEOUT_MS 30000UL // 30 másodperc próbálkozási időkorlát

/**
 * @brief A vett nyugalmi hang alapján keresi a Goertzel-szűrők frekvenciáját.
 *
 * A hangolás egy dekódolt távirat alapján igazolódik, ami önmagában nem
 * jelenti azt, hogy az idő alkalmas a DCF77-adás engedélyezésére.
 */
class HgaAutoTuner {
  public:
    /**
     * @brief Létrehozza a hangolót az alapértelmezett frekvenciával, keresési előzmény nélkül.
     */
    HgaAutoTuner() {}

    /**
     * @brief Visszaadja az aktuális alsó frekvenciát Hz-ben.
     * @return Az aktuális alsó frekvencia Hz-ben.
     */
    uint16_t lowFrequency() const { return lowFrequency_; }

    /**
     * @brief Jelzi, hogy történt-e már hangolási kísérlet.
     * @return Igaz, ha történt már hangolási kísérlet.
     */
    bool attempted() const { return attempted_; }

    /**
     * @brief Jelzi, hogy van-e már megerősített frekvencia.
     * @return Igaz, ha van már megerősített frekvencia.
     */
    bool hasConfirmedFrequency() const { return hasConfirmedFrequency_; }

    /**
     * @brief Jelzi, hogy az aktuális hangolás megerősített-e.
     * @return Igaz, ha az aktuális hangolás megerősített.
     */
    bool confirmed() const { return confirmed_; }

    /**
     * @brief Jelzi, hogy a hangoló jelenleg kereshet-e.
     * @param now Az aktuális idő milliszekundumban.
     * @param haveTime Van-e érvényes időadat.
     * @param lastFrameMs Az utolsó időtávirat időpontja milliszekundumban.
     * @return Igaz, ha a keresés engedélyezett.
     */
    bool searching(uint32_t now, bool haveTime, uint32_t lastFrameMs) const;

    /**
     * @brief Betölti és rögzíti a korábban igazolt hangolást.
     * @param lowFrequency Az alsó frekvencia Hz-ben.
     */
    void loadCalibration(uint16_t lowFrequency);

    /**
     * @brief Egy dekódolt időtávirat alapján igazolja és rögzíti az aktuális hangolást.
     *
     * Ez a frekvencia igazolása, nem a két külön táviratot igénylő időmegerősítés.
     */
    void confirm();

    /**
     * @brief Újraindítja a pásztázási számlálókat a beállított frekvencia megtartásával.
     */
    void resetScan();

    /**
     * @brief Feloldja a mentett és a futás közben igazolt hangolás zárolását.
     */
    void restartSearch();

    /**
     * @brief Feldolgozza a Goertzel eredményét és frissíti az automatikus hangolás állapotát
     * @param goertzel A Goertzel objektum, amely az aktuális frekvencia komponenseket tartalmazza
     * @param now Az aktuális idő milliszekundumban
     * @param haveTime Jelzi, hogy van-e rendelkezésre álló idő
     * @param lastFrameMs Az utolsó keret ideje milliszekundumban
     * @return Igaz, ha az alsó frekvencia megváltozott, hamis egyébként.
     */
    bool push(const HgaGoertzel &goertzel, uint32_t now, bool haveTime, uint32_t lastFrameMs);

  private:
    /**
     * @brief Kiszámítja két frekvencia közötti távolságot
     * @param a Az első frekvencia
     * @param b A második frekvencia
     * @return A két frekvencia közötti abszolút különbség
     */
    static uint16_t distance(uint16_t a, uint16_t b) { return a > b ? a - b : b - a; }

    uint16_t minScore_[HGA_TUNER_BIN_COUNT] = {};                 // A bin pontszáma: a hang részaránya az ablak teljes váltakozó energiájában
    uint32_t lastAttemptMs_ = 0;                                  // Az utolsó hangolási kísérlet időpontja milliszekundumban
    int16_t probeCoefficient_ = 0;                                // A Goertzel koefficiens a jelenlegi binhez
    uint16_t lowFrequency_ = HGA_LOW_FREQUENCY_DEFAULT;           // Az aktuális alsó frekvencia Hz-ben
    uint16_t lastConfirmedFrequency_ = HGA_LOW_FREQUENCY_DEFAULT; // Az utoljára igazolt alsó frekvencia Hz-ben
    uint8_t tick_ = 0;                                            // A belső számláló a hangolási folyamatban
    uint8_t index_ = 0;                                           // Az aktuális bin index a hangolási folyamatban
    uint8_t coefficientIndex_ = 255;                              // Az aktuális Goertzel koefficiens index
    uint8_t sweep_ = 0;                                           // A sweep állapota a hangolási folyamatban
    bool attempted_ = false;                                      // Jelzi, hogy történt-e már hangolási kísérlet
    bool hasConfirmedFrequency_ = false;                          // Jelzi, hogy van-e már igazolt frekvencia
    bool confirmed_ = false;                                      // Jelzi, hogy az aktuális hangolás igazolt-e
    bool calibrationLocked_ = false;                              // Jelzi, hogy a kalibráció zárolva van-e
    bool mustSearch_ = false;                                     // Törlés után egy teljes keresés megelőzi az új zárolást.
};
