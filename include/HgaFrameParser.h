/**
 * @file HgaFrameParser.h
 * @brief Érvényes EFR időadatot keres.
 */
#pragma once

#include <stdint.h>

#include "HgaTime.h"
#include "defines.h"

/**
 * @brief EFR-táviratokat keretez és érvényes  időadatot keres.
 *
 * A változó hosszúságú keret alakja: "0x68 [L] [L] 0x68", [L] bájt (vezérlő, A1, A2, adat), additív ellenőrzőösszeg, 0x16.
 * Időadatként csak a 10 bájtos, 0 című keretet fogadja el; a dátum- és időmezőket bináris értékként értelmezi.
 * Jelzi az FF FF cím felismerését, és az érvényes körözvény adatmezőjét is elérhetővé teszi.
 * A félbeszakadt keretet két másodperc bájtszünet után eldobja.
 */
class HgaFrameParser {
  public:
    static constexpr uint32_t FRAME_TIMEOUT_MS = 2000UL;

    /**
     * @brief Eldobja a részben összegyűjtött táviratot.
     */
    void reset() {
        used_ = 0;
        discardRemaining_ = 0;
        broadcastReady_ = false;
    }

    /**
     * @brief Egy soros bájtot feldolgoz, és teljes keretnél ellenőrzi az időt.
     *
     * @param b A következő dekódolt bájt.
     * @param[out] time Az érvényes időadat; csak siker esetén módosul.
     * @param now A bájt feldolgozásának időpontja ezredmásodpercben.
     * @return Igaz, ha érvényes időtáviratból új időadatot adott vissza.
     */
    bool push(uint8_t b, HgaTime::Time &time, uint32_t now);

    /**
     * @brief Jelzi, hogy a keret és a közelmúltbeli bájtok alapján vételi szünet van-e.
     * @param now Az aktuális rendszeridő milliszekundumban.
     * @return Igaz, ha a legutóbbi bájt és a keret állapota vételi szünetet jelez.
     */
    bool idle(uint32_t now) const {
        uint32_t elapsed = now - lastByteMs_;
        return elapsed >= 100UL && (!(used_ || discardRemaining_) || elapsed >= FRAME_TIMEOUT_MS);
    }

    /**
     * @brief Jelzi, hogy az utolsó bájt a körözvény címének második bájtja volt-e.
     * @return Igaz, ha a felismert cím FF FF.
     */
    bool broadcastAddressReady() const { return used_ == 7 && frame_[5] == 0xFF && frame_[6] == 0xFF; }

    /**
     * @brief Jelzi, hogy az utolsó bájt érvényes körözvénykeretet zárt-e le.
     * @return Igaz, ha érvényes körözvénykeret készült el.
     */
    bool broadcastReady() const { return broadcastReady_; }

    /**
     * @brief A legutóbbi körözvény adatmezőjére mutat.
     * @return Az adatmező címe, amely a következő push vagy reset hívásig érvényes.
     */
    const uint8_t *broadcastData() const { return &frame_[7]; }

    /**
     * @brief Visszaadja a felismert körözvény adatmezőjének hosszát.
     * @return Az adatmező hossza bájtban.
     */
    uint8_t broadcastLength() const { return frame_[1] - 3; }

    /**
     * @brief Visszaadja a felismert körözvény vezérlőbájtját.
     * @return A keret vezérlőbájtja.
     */
    uint8_t broadcastControl() const { return frame_[4]; }

  private:
    uint8_t frame_[25] = {};       // A legfeljebb 19 adatbájtos keret tárolása
    bool broadcastReady_ = false;  // Van érvényes körözvénykeret.
    uint8_t used_ = 0;             // A keretben felhasznált bájtok száma
    uint8_t discardRemaining_ = 0; // Az átugrandó nem időkeret hátralévő bájtjai
    uint32_t lastByteMs_ = 0;      // Az utolsó bájt időbélyege milliszekundumban
};
