/**
 * @file HgaSignalQuality.h
 * @brief A nyugalmi hangból számított, tájékoztató jel–zaj becslés.
 */
#pragma once

#include <stdint.h>

/**
 * @brief A Nano vevőjének simított, korlátozott SNR-becslése.
 *
 * A becslés a lekevert jel két hangjának és teljes AC-energiájának
 * arányából készül; nem kalibrált rádiófrekvenciás mérés.
 */
class HgaSignalQuality {
  public:
    /**
     * @brief Feldolgoz egy, névleg 10 ms-onként kapott energiaablakot.
     * @param low Az alsó hang Goertzel-energiája.
     * @param high A felső hang Goertzel-energiája.
     * @param acEnergy Az ablak teljes váltakozó energiája.
     */
    void push(int32_t low, int32_t high, uint32_t acEnergy);

    /**
     * @brief Törli a nyugalmi hangot és az összegyűjtött becslést.
     */
    void reset();

    /**
     * @brief Kiolvassa a jelenleg elérhető jel–zaj becslést.
     * @param[out] db A becsült arány dB-ben, −20 és +20 között; csak érvényes esetben módosul.
     * @return Igaz, ha már rendelkezésre áll becslés.
     */
    bool estimate(int8_t &db) const;

  private:
    uint32_t signal_ = 0;    // A jel energiája.
    uint32_t noise_ = 0;     // A zaj energiája.
    uint8_t idleTicks_ = 0;  // A nyugalmi állapotban eltelt ablakok száma.
    bool available_ = false; // Jelzi, hogy van érvényes becslés.
};
