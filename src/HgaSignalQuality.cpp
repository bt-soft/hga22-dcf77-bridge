/**
 * @file HgaSignalQuality.cpp
 * @brief A Nano projektből átvett, nyugalmi hangra korlátozott SNR-becslés.
 */
#include "HgaSignalQuality.h"

namespace {
// A jel–zaj arány becsléséhez használt küszöbértékek.
constexpr uint16_t THRESHOLDS[] = {288, 362, 456, 574, 722, 909, 1144, 1440, 1813, 2282, 2873, 3617, 4553, 5732, 7216, 9084, 11436, 14396, 18124, 22817};
} // namespace

/**
 * @brief Elveti a nyugalmi hang előzményeit és a simított jel–zaj becslést.
 */
void HgaSignalQuality::reset() {
    signal_ = 0;
    noise_ = 0;
    idleTicks_ = 0;
    available_ = false;
}

/**
 * @brief Nyugalmi hang esetén frissíti a simított jel- és zajenergia-becslést.
 *
 * A bemeneteket névleg 10 ms-onként várja; a becslés nem kalibrált mérés.
 * @param low Az alsó hang relatív Goertzel-energiája.
 * @param high A felső hang relatív Goertzel-energiája.
 * @param acEnergy A mérési ablak teljes váltakozó energiája.
 */
void HgaSignalQuality::push(int32_t low, int32_t high, uint32_t acEnergy) {
    if (low <= high || low < 200 || static_cast<uint64_t>(low) * 10U < static_cast<uint64_t>(acEnergy) * 25U) {
        idleTicks_ = 0;
        return;
    }
    if (idleTicks_ < 8) {
        ++idleTicks_;
    }
    if (idleTicks_ < 8 || acEnergy == 0) {
        return;
    }
    uint32_t tone = (static_cast<uint32_t>(low) + 10U) / 20U;
    if (tone > acEnergy) {
        tone = acEnergy;
    }
    const uint32_t noise = acEnergy - tone;
    if (!available_) {
        signal_ = tone;
        noise_ = noise;
        available_ = true;
    } else {
        signal_ = static_cast<uint32_t>((static_cast<uint64_t>(signal_) * 31U + tone) / 32U);
        noise_ = static_cast<uint32_t>((static_cast<uint64_t>(noise_) * 31U + noise) / 32U);
    }
}

/**
 * @brief Kiolvassa a rendelkezésre álló, egész decibelre korlátozott becslést.
 * @param[out] db A becsült jel–zaj arány dB-ben, −20 és +20 között; hiányzó becslésnél nem módosul.
 * @return Igaz, ha már rendelkezésre áll becslés.
 */
bool HgaSignalQuality::estimate(int8_t &db) const {
    if (!available_) {
        return false;
    }
    if (signal_ == 0) {
        db = -20;
        return true;
    }
    if (noise_ == 0) {
        db = 20;
        return true;
    }
    const bool negative = signal_ < noise_;
    const uint32_t larger = negative ? noise_ : signal_;
    const uint32_t smaller = negative ? signal_ : noise_;
    const uint64_t ratio = static_cast<uint64_t>(larger) * 256U / smaller;
    uint8_t magnitude = 0;
    while (magnitude < 20 && ratio >= THRESHOLDS[magnitude]) {
        ++magnitude;
    }
    db = negative ? -static_cast<int8_t>(magnitude) : static_cast<int8_t>(magnitude);
    return true;
}
