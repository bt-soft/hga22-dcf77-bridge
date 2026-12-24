
/**
 * @file HgaGoertzel.h
 * @brief Két Goertzel-szűrővel méri az FSK két frekvenciájának energiáját.
 * A HGA_AUTO_TUNE_ENABLED makró engedélyezése esetén a szűrők automatikusan hangolódnak a célfrekvenciákhoz.
 */
#pragma once

#include <stdint.h>

#include "defines.h"

// A 1900/2240 Hz-es alapértékekhez előre kiszámított Q14-együtthatók.
#if HGA_SAMPLE_RATE_HZ == 8000 && HGA_LOW_FREQUENCY_DEFAULT == 1900 && HGA_HIGH_FREQUENCY_OFFSET_DEFAULT == 340
#define HGA_GOERTZEL_PRECALCULATED_DEFAULTS 1
#define HGA_GOERTZEL_DEFAULT_LOW_COEFFICIENT 2571
#define HGA_GOERTZEL_DEFAULT_HIGH_COEFFICIENT (-6140)
#else
#define HGA_GOERTZEL_PRECALCULATED_DEFAULTS 0
#endif

/**
 * @brief Két Goertzel-szűrővel méri az FSK két frekvenciájának energiáját.
 *
 * 8 kHz-es mintavételt feltételez; egy ablak 40 mintából áll, az újabb eredmények 10 mintánként készülnek.
 * A célfrekvenciák alapértékét a defines.h adja meg; az energiák relatív értékek.
 * A szűrők az aktuális ablak átlagával távolítják el az egyenkomponenst.
 */
class HgaGoertzel {
  public:
#if !HGA_GOERTZEL_PRECALCULATED_DEFAULTS
    /** @brief Kiszámítja az alapértelmezett célfrekvenciák együtthatóit. */
    HgaGoertzel();
#endif

#if HGA_AUTO_TUNE_ENABLED || HGA_TUNING_EEPROM_ENABLED || !HGA_GOERTZEL_PRECALCULATED_DEFAULTS
    /**
     * @brief Kiszámítja egy frekvencia Goertzel-együtthatóját.
     * @param frequency A frekvencia Hz-ben.
     * @return Az együttható Q14-es fixpontos alakja.
     */
    static int16_t coefficient(uint16_t frequency);
#endif

#if HGA_AUTO_TUNE_ENABLED || HGA_TUNING_EEPROM_ENABLED
    /**
     * @brief Beállítja a két célfrekvencia együtthatóit.
     * @param frequency Az alsó célfrekencia Hz-ben.
     */
    void setLowFrequency(uint16_t frequency);

    /**
     * @brief Megméri az aktuális ablak energiáját egy választott együtthatóval.
     * @param probeCoefficient A vizsgált frekvencia Q14-es együtthatója.
     * @return A vizsgált frekvencia relatív energiája.
     */
    int32_t probe(int16_t probeCoefficient) const { return energy(probeCoefficient, (sum_ + WINDOW_SIZE / 2U) / WINDOW_SIZE); }
#endif

    /** @brief Elveti az eddig gyűjtött mintákat és új ablakot kezd. */
    void reset();

    /**
     * @brief Egy mintát ad az ablakhoz, és szükség esetén új energiákat számít.
     *
     * @param sample Az ADC 8 bites, 128 körül előfeszített mintája.
     * @param[out] low Az alacsonyabb frekvencia energiája, ha van új eredmény.
     * @param[out] high A magasabb frekvencia energiája, ha van új eredmény.
     * @return Igaz, ha új eredményt írt a low és high paraméterekbe.
     */
    bool push(uint8_t sample, int32_t &low, int32_t &high);

    /**
     * @brief A teljes ablak egyenkomponens nélküli energiáját méri.
     *
     * @param[out] result Az ablak relatív váltakozó energiája.
     * @return Igaz, ha már rendelkezésre áll teljes ablak.
     */
    bool acEnergy(uint32_t &result) const;

  private:
    static constexpr uint8_t WINDOW_SIZE = 40U; // A Goertzel-ablak mintáinak száma.
    static constexpr uint8_t HOP_SIZE = 10U;   // Ennyi új mintánként készül eredmény.

    /**
     * @brief Kiszámítja az aktuális ablak energiáját egy Goertzel-együtthatóval.
     *
     * @param coefficient A 2·cos(2πf/fs) együttható Q14-es fixpontos alakja.
     * @param mean Az ablak kerekített átlaga.
     * @return Az adott frekvencia relatív energiája.
     */
    int32_t energy(int16_t coefficient, int16_t mean) const;

    uint8_t window_[WINDOW_SIZE] = {}; // Az aktuális ablak mintái.
    uint8_t pos_ = 0;         // Az aktuális pozíció az ablakban.
    uint8_t count_ = 0;       // A minták száma az ablakban.
    uint8_t hop_ = 0;         // A minták közötti lépésköz.
    uint16_t sum_ = 0;        // Az ablak mintáinak összege.
#if HGA_AUTO_TUNE_ENABLED || HGA_TUNING_EEPROM_ENABLED || !HGA_GOERTZEL_PRECALCULATED_DEFAULTS
#if HGA_GOERTZEL_PRECALCULATED_DEFAULTS
    int16_t lowCoefficient_ = HGA_GOERTZEL_DEFAULT_LOW_COEFFICIENT;
    int16_t highCoefficient_ = HGA_GOERTZEL_DEFAULT_HIGH_COEFFICIENT;
#else
    int16_t lowCoefficient_;
    int16_t highCoefficient_;
#endif
#endif
};
