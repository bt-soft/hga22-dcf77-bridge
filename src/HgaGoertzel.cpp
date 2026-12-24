/**
 * @file HgaGoertzel.cpp
 * @brief HGA Goertzel algoritmus.
 */

#include <math.h>

#include "HgaGoertzel.h"

#if HGA_AUTO_TUNE_ENABLED || HGA_TUNING_EEPROM_ENABLED || !HGA_GOERTZEL_PRECALCULATED_DEFAULTS
namespace {
constexpr float Q14_DOUBLE_SCALE = 32768.0f; // A 2 · cos érték Q14-es skálázása: 2 · 2^14.
constexpr float TWO_PI = 6.28318530718f;    // Egy teljes kör radiánban.
} // namespace

/**
 * @brief Kiszámítja a Goertzel-együtthatót a megadott frekvenciához.
 *
 * @param frequency A célfrekvencia hertzben.
 * @return A Goertzel-együttható Q14-es fixpontos alakja.
 */
int16_t HgaGoertzel::coefficient(uint16_t frequency) {
    float value = Q14_DOUBLE_SCALE * cosf(TWO_PI * frequency / static_cast<float>(HGA_SAMPLE_RATE_HZ));
    return value >= 0 ? value + 0.5f : value - 0.5f;
}
#endif

#if !HGA_GOERTZEL_PRECALCULATED_DEFAULTS
/**
 * @brief Konstruktor a HgaGoertzel osztályhoz.
 * Inicializálja az alacsony és magas frekvenciákhoz tartozó Goertzel-együtthatókat.
 */
HgaGoertzel::HgaGoertzel() : lowCoefficient_(coefficient(HGA_LOW_FREQUENCY_DEFAULT)), highCoefficient_(coefficient(HGA_LOW_FREQUENCY_DEFAULT + HGA_HIGH_FREQUENCY_OFFSET_DEFAULT)) {}
#endif

#if HGA_AUTO_TUNE_ENABLED || HGA_TUNING_EEPROM_ENABLED
/**
 * @brief Beállítja az alacsony frekvenciát és a hozzá tartozó Goertzel-együtthatót.
 *
 * @param frequency Az új alsó célfrekvencia hertzben; a felsőt a beállított eltolás adja.
 */
void HgaGoertzel::setLowFrequency(uint16_t frequency) {
#if HGA_GOERTZEL_PRECALCULATED_DEFAULTS
    lowCoefficient_ = frequency == HGA_LOW_FREQUENCY_DEFAULT ? HGA_GOERTZEL_DEFAULT_LOW_COEFFICIENT : coefficient(frequency);
    highCoefficient_ = frequency == HGA_LOW_FREQUENCY_DEFAULT ? HGA_GOERTZEL_DEFAULT_HIGH_COEFFICIENT : coefficient(frequency + HGA_HIGH_FREQUENCY_OFFSET_DEFAULT);
#else
    lowCoefficient_ = coefficient(frequency);
    highCoefficient_ = coefficient(frequency + HGA_HIGH_FREQUENCY_OFFSET_DEFAULT);
#endif
}
#endif

/**
 * @brief Visszaállítja a Goertzel-ablak állapotát.
 * Az ablak pozícióját, a minták számát, a hop számlálót és az összegét nullázza.
 */
void HgaGoertzel::reset() {
    pos_ = 0;   // ablak pozíciójának visszaállítása
    count_ = 0; // eddig gyűjtött minták száma
    hop_ = 0;   // minták száma az utolsó eredmény óta
    sum_ = 0;   // ablak összege
}

/**
 * @brief Új mintát nyom az ablakba, és kiszámítja az alacsony és magas frekvenciák energiáját.
 *
 * @param sample Az új, 8 bites ADC-minta.
 * @param[out] low Az alsó frekvencia energiája, ha új eredmény készült.
 * @param[out] high A felső frekvencia energiája, ha új eredmény készült.
 * @return Igaz, ha új energiákat írt a kimeneti paraméterekbe.
 */
bool HgaGoertzel::push(uint8_t sample, int32_t &low, int32_t &high) {

    // Ha az ablak már tele van, el kell távolítani a legrégebbi mintát az összegből.
    if (count_ == WINDOW_SIZE) {
        sum_ -= window_[pos_];
    }
    window_[pos_] = sample;
    sum_ += sample;
    // Az új mintát hozzáadjuk az ablakhoz és az összeghez.
    if (++pos_ == WINDOW_SIZE) {
        pos_ = 0;
    }
    // Ha az ablak még nem telt meg, növeljük a minták számát.
    if (count_ < WINDOW_SIZE && ++count_ < WINDOW_SIZE) {
        return false;
    }
    // Ha az ablak már elég mintát tartalmaz, ellenőrizzük a hop számlálót.
    if (++hop_ < HOP_SIZE) {
        return false;
    }
    hop_ = 0;
    int16_t mean = (sum_ + WINDOW_SIZE / 2U) / WINDOW_SIZE; // Az ablak kerekített átlaga
#if HGA_AUTO_TUNE_ENABLED || HGA_TUNING_EEPROM_ENABLED || !HGA_GOERTZEL_PRECALCULATED_DEFAULTS
    low = energy(lowCoefficient_, mean);
    high = energy(highCoefficient_, mean);
#else
    low = energy(HGA_GOERTZEL_DEFAULT_LOW_COEFFICIENT, mean);
    high = energy(HGA_GOERTZEL_DEFAULT_HIGH_COEFFICIENT, mean);
#endif
    return true;
}
/**
 * @brief Kiszámítja az AC energiát az ablakban.
 *
 * @param[out] result Az ablak váltakozó energiája; csak teljes ablak esetén módosul.
 * @return Igaz, ha a teljes ablak energiája rendelkezésre áll.
 */
bool HgaGoertzel::acEnergy(uint32_t &result) const {

    // Ha az ablak még nem telt meg, nem tudunk AC energiát számítani.
    if (count_ < WINDOW_SIZE) {
        return false;
    }
    int32_t sum = static_cast<int32_t>(sum_) - static_cast<int32_t>(WINDOW_SIZE) * 128;
    uint32_t squares = 0;

    // Az ablakösszeg már rendelkezésre áll, itt csak a négyzetösszeget számoljuk.
    for (uint8_t i = 0; i < WINDOW_SIZE; ++i) {
        int16_t x = window_[i] - 128;
        squares += x * x;
    }

    // Az összeg négyzetét levonjuk a négyzetek összegéből, hogy megkapjuk az AC energiát.
    result = squares - sum * sum / WINDOW_SIZE;
    return true;
}
/**
 * @brief Kiszámítja a Goertzel-energia értékét a megadott együttható és az ablak átlagának alapján.
 *
 * @param coefficient A célfrekvencia Q14-es Goertzel-együtthatója.
 * @param mean Az aktuális ablak kerekített mintaátlaga.
 * @return A vizsgált frekvencia relatív energiája.
 */
int32_t HgaGoertzel::energy(int16_t coefficient, int16_t mean) const {
    int16_t a = 0, b = 0;
    uint8_t index = pos_;

    // Kezdő index az ablak aktuális pozíciója.
    for (uint8_t i = 0; i < WINDOW_SIZE; ++i) {
        // Az aktuális mintát az ablakból kivonjuk az átlaghoz képest.
        int16_t x = window_[index] - mean;
        if (++index == WINDOW_SIZE) {
            index = 0;
        }

        // Goertzel-algoritmus lépése: a következő állapot kiszámítása az aktuális mintából és az előző állapotokból.
        int16_t next = x + ((static_cast<int32_t>(coefficient) * a) >> 14) - b;
        b = a;
        a = next;
    }

    // Az energia kiszámítása a Goertzel-együttható és az állapotok alapján.
    return static_cast<int32_t>(a) * a + static_cast<int32_t>(b) * b - ((static_cast<int32_t>(coefficient) * a) >> 14) * b;
}
