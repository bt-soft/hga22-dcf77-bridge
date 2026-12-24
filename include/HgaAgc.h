/**
 * @file HgaAgc.h
 * @brief Lépcsős automatikus erősítésszabályozás (AGC) az U1D fokozaton.
 *
 * Az U1D három AGC-ágát a Pico GPIO-k alacsony kimeneti szinttel földre
 * kapcsolják, bemeneti módban pedig nagy impedanciára állítják. A lábak
 * feszültségét minden működési és átmeneti állapotban ellenőrizni kell.
 *
 * Négy különböző érvényes idő után eggyel kisebb fokozatot próbál ki.
 * Sikertelen próba esetén visszaáll az utolsó igazolt fokozatra.
 */
#pragma once

#include <stdint.h>

#include "HgaTime.h"
#include "defines.h"

// A legnagyobb erősítést adó fokozat (mindhárom ág bekapcsolva).
#define HGA_AGC_MAX_GAIN_INDEX 7

// A 3,3 V-os jel és ADC-referencia esetére átvett kísérleti határok.
#define HGA_AGC_CLIP_LOW 3
#define HGA_AGC_CLIP_HIGH 252

// Ennyi szélső minta egy 10 ms-os időközben már túlvezérlés.
#define HGA_AGC_CLIP_LIMIT 2

// Váltás utáni várakozás 10 ms-os lépésekben (240 ms).
#define HGA_AGC_HOLDOFF_TICKS 24

// A csökkentéshez (0,6 s), illetve a növeléshez (2 s) szükséges egymás utáni mérések száma.
#define HGA_AGC_LOUD_TICKS 60
#define HGA_AGC_QUIET_TICKS 200

// Az exponenciális átlagolás osztója (kb. 0,3 s időállandó).
#define HGA_AGC_AVERAGE_DIVISOR 32
#define HGA_AGC_FRAME_DEDUPE_MS 500U
#define HGA_AGC_FRAME_LOSS_TIMEOUT_MS 30000UL

// Ennyi különböző érvényes időérték után próbálunk egy fokozattal kisebb erősítést.
#define HGA_AGC_FRAMES_TO_PROBE 4

/**
 * @brief Lépcsős AGC: az ADC-szint alapján választ erősítési fokozatot.
 *
 * A fokozat bitjei: 0 = 47 kΩ, 1 = 22 kΩ, 2 = 10 kΩ ágat kapcsolja.
 * A nagyobb index nagyobb erősítést jelent (0 = mindhárom ág kikapcsolva).
 */
class HgaAgc {

  public:
    /**
     * @brief Az aktuális fokozatról újraindítja az AGC-t.
     *
     * Törli a korábbi méréseket és próbákat, és a hardveres AGC-lábakat is
     * a megtartott fokozatnak megfelelően állítja be.
     */
    void restart();

    /**
     * @brief Beállítja a hardveres erősítési fokozatot.
     * @param index Az erősítési fokozat (0–7).
     */
    static void applyGain(uint8_t index);

    /**
     * @brief Nyilvántartja a kivezérelt (szélső értékű) ADC-mintákat.
     * @param sample Az ADC 8 bites mintája.
     */
    void noteSample(uint8_t sample) {
        if ((sample <= HGA_AGC_CLIP_LOW || sample >= HGA_AGC_CLIP_HIGH) && clipCount_ < 255) {
            ++clipCount_;
        }
    }

    /**
     * @brief Jelzi, hogy a dekóder érvényes időtáviratot fogadott.
     * @param received A dekódolt idő a párhuzamos dekóderek eredményeinek szűréséhez.
     * @param now A rendszeridő milliszekundumban.
     */
    void noteValidFrame(const HgaTime::Time &received, uint32_t now);

    /**
     * @brief Az AGC léptetése egy 10 ms-os mérés alapján.
     *
     * A szabályozott mennyiség a célhang (a két FSK-frekvencia közül az erősebb)
     * teljesítménye, nem a teljes váltakozó energia: a mért zajszint nagyrészt
     * nem függ az U1D erősítésétől, ezért a teljes energia nem követi a jelet.
     *
     * @param tonePower A célhang teljesítménye a 40 mintás ablak négyzetösszegének egységében.
     * @param now A rendszeridő milliszekundumban.
     * @return Igaz, ha az erősítési fokozat megváltozott.
     */
    bool update(uint32_t tonePower, uint32_t now);

    /**
     * @brief Az aktuális erősítési fokozat lekérdezése.
     * @return Az aktuális fokozat 0 és 7 között.
     */
    uint8_t gainIndex() const { return index_; }

    /**
     * @brief A simított célhangenergia lekérdezése.
     * @return A simított célhangenergia nemnegatív értéke.
     */
    uint32_t averageEnergy() const { return average_ > 0 ? average_ : 0; }

  private:
    /**
     * @brief Egy fokozatnyit változtat az erősítésen.
     * @param delta +1 vagy -1.
     * @return Mindig igaz.
     */
    bool step(int8_t delta);

    uint8_t index_ = HGA_AGC_MAX_GAIN_INDEX; // Induláskor a maximális erősítés van beállítva.
    uint8_t clipCount_ = 0;                  // A klippek (túlvezérlések) számlálója.
    uint8_t holdoff_ = 0;                    // A holdoff idő számlálója.
    uint8_t loudTicks_ = 0;                  // A hangos minták számlálója.
    uint8_t quietTicks_ = 0;                 // A halk minták számlálója.
    uint8_t validFramesAtGain_ = 0;          // Az aktuális fokozaton igazolt különböző időértékek.
    bool averageValid_ = false;              // Az átlag érvényességét jelző flag.
    int32_t average_ = 0;                    // Az exponenciálisan átlagolt célhangenergia.
    bool hasValidFrame_ = false;             // Van érvényes keret.
    bool hasAcceptedTime_ = false;           // Van korábban elfogadott időérték.
    HgaTime::Time lastAcceptedTime_ = {};          // Az ismételt dekódereredmények szűréséhez.
    bool probePending_ = false;              // Következő update-ben csökkenteni kell a fokozatot.
    bool probingLowerGain_ = false;          // Egy fokozattal kisebb erősítés van tesztelve.
    bool lowerGainProbeStopped_ = false;     // Sikertelen próba után nem próbálunk újra lefelé.
    uint32_t lastValidFrameMs_ = 0;          // Az utolsó érvényes keret ideje milliszekundumban.
    uint32_t lastRecoveryMs_ = 0;            // Az utolsó keret vagy vételkeresési lépés időpontja.
};
