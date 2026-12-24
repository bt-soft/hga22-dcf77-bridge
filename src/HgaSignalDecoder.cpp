/**
 * @file HgaSignalDecoder.cpp
 * @brief A HGA22-minták frekvenciadöntése és párhuzamos táviratdekódolása.
 */
#include "HgaSignalDecoder.h"

#if HGA_TUNING_EEPROM_ENABLED
#include "HgaCalibration.h"
#endif

namespace {
constexpr uint32_t MIN_REFERENCE = 1000; // A referenciaérték minimuma.
}

/**
 * @brief Futás közben ki- vagy bekapcsolja az automatikus erősítésszabályozást.
 *
 * Állapotváltáskor alaphelyzetbe állítja az AGC-t és a részleges jelfeldolgozást,
 * az erősítést pedig a maximális fokozatra kapcsolja. Fordításkor letiltott
 * AGC esetén a kérésnek nincs hatása.
 * @param enabled Igaz az AGC engedélyezéséhez, hamis a maximális fix erősítéshez.
 */
void HgaSignalDecoder::setAgcEnabled(bool enabled) {
#if HGA_AGC_ENABLED
    if (enabled == agcEnabled_) {
        return;
    }
    agcEnabled_ = enabled;
    agc_ = HgaAgc{};
    restartAgc();
#else
    (void)enabled;
#endif
}

/**
 * @brief Törli az AGC előzményeit és újraindítja a részleges jelfeldolgozást.
 *
 * Az AGC engedélyezése, az aktuális fokozat és a beállított frekvencia
 * változatlan marad.
 */
void HgaSignalDecoder::restartAgc() {
#if HGA_AGC_ENABLED
    agc_.restart();
#endif
    reset();
}

/**
 * @brief Elveti a futó hangolás igazolását, és új frekvenciakeresést kezdeményez.
 *
 * A Goertzel-szűrőt alapfrekvenciára, a részleges dekóderállapotot és a
 * távirat-előzményt alaphelyzetbe állítja. A tartós rekord törlése a hívó feladata.
 */
void HgaSignalDecoder::restartTuning() {
#if HGA_AUTO_TUNE_ENABLED
    tuner_.restartSearch();
#endif
    lowFrequency_ = HGA_LOW_FREQUENCY_DEFAULT;
    goertzel_.setLowFrequency(lowFrequency_);
    haveFrame_ = false;
    lastFrameMs_ = 0;
#if HGA_TUNING_EEPROM_ENABLED
    calibrationLoaded_ = false;
#endif
    reset();
}

/**
 * @brief Eldobja a részleges jelfeldolgozást, de megtartja a beállított frekvenciát.
 */
void HgaSignalDecoder::reset() {
    goertzel_.reset();
#if HGA_AUTO_TUNE_ENABLED
    tuner_.resetScan();
#endif
    adaptiveEarly_.reset();
    adaptiveNormal_.reset();
    fixedEarly_.reset();
    lowReference_ = 0;
    highReference_ = 0;
    referenceTick_ = 0;
    weakRun_ = 0;
    signalPresent_ = false;
    lastAdaptive_ = false;
    lastFixed_ = false;
    carrierDetector_.reset();
    quality_.reset();
    carrierPresent_ = false;
    carrierTick_ = 0;
}

#if HGA_TUNING_EEPROM_ENABLED
/**
 * @brief Érvényes korábbi hangolást állít be a Goertzel-szűrőknek.
 * @param frequency Az alsó célfrekvencia hertzben, 1200 és 3000 között.
 * @return Igaz, ha a frekvencia a támogatott tartományba esik.
 */
bool HgaSignalDecoder::loadCalibration(uint16_t frequency) {
    if (!HgaCalibrationRecord::validFrequency(frequency)) {
        return false;
    }
    lowFrequency_ = frequency;
    goertzel_.setLowFrequency(frequency);
#if HGA_AUTO_TUNE_ENABLED
    tuner_.loadCalibration(frequency);
#endif
    calibrationLoaded_ = true;
    return true;
}
#endif

/**
 * @brief Egy karakterben megadja a hangolás aktuális diagnosztikai állapotát.
 * @param now Az aktuális monoton idő milliszekundumban.
 * @return S: keresés, C: friss igazolás, P: próbálkozás, egyébként '-'.
 */
char HgaSignalDecoder::tuningStatus(uint32_t now) const {
#if HGA_AUTO_TUNE_ENABLED
    if (tuner_.searching(now, haveFrame_, lastFrameMs_)) {
        return 'S';
    }
    if (tuner_.confirmed() && haveFrame_ && now - lastFrameMs_ < 30000U) {
        return 'C';
    }
    return tuner_.attempted() ? 'P' : '-';
#elif HGA_TUNING_EEPROM_ENABLED
    return calibrationLoaded_ && haveFrame_ && now - lastFrameMs_ < 30000U ? 'C' : '-';
#else
    (void)now;
    return '-';
#endif
}

/**
 * @brief Frissíti és időnként csökkenti a két hang energiájának referenciaértékét.
 * @param low Az alsó hang relatív energiája.
 * @param high A felső hang relatív energiája.
 */
void HgaSignalDecoder::updateReferences(int32_t low, int32_t high) {
    if (low > 0 && static_cast<uint32_t>(low) > lowReference_) {
        lowReference_ = static_cast<uint32_t>(low);
    }
    if (high > 0 && static_cast<uint32_t>(high) > highReference_) {
        highReference_ = static_cast<uint32_t>(high);
    }
    if (++referenceTick_ >= 64) {
        referenceTick_ = 0;
        lowReference_ -= (lowReference_ >> 8) + (lowReference_ > 0 ? 1U : 0U);
        highReference_ -= (highReference_ >> 8) + (highReference_ > 0 ? 1U : 0U);
    }
}

/**
 * @brief A hangok saját referenciaértékéhez viszonyítva kiválasztja az erősebbet.
 * @param low Az alsó hang relatív energiája.
 * @param high A felső hang relatív energiája.
 * @return Igaz, ha a felső hangot választja.
 */
bool HgaSignalDecoder::adaptiveDecision(int32_t low, int32_t high) const {
    if (lowReference_ < MIN_REFERENCE || highReference_ < MIN_REFERENCE) {
        return high > low - low / 2;
    }
    const uint32_t lowValue = low > 0 ? static_cast<uint32_t>(low) : 0;
    const uint32_t highValue = high > 0 ? static_cast<uint32_t>(high) : 0;
    uint32_t maximum = lowReference_ > highReference_ ? lowReference_ : highReference_;
    if (lowValue > maximum) {
        maximum = lowValue;
    }
    if (highValue > maximum) {
        maximum = highValue;
    }
    uint8_t shift = 5;
    while ((maximum >> shift) > 65535U) {
        ++shift;
    }
    const uint16_t lowScaled = lowValue >> shift;
    const uint16_t highScaled = highValue >> shift;
    const uint16_t lowReferenceScaled = lowReference_ >> shift;
    const uint16_t highReferenceScaled = highReference_ >> shift;
    const uint16_t relaxed = (highReferenceScaled / 100U) * HGA_ADAPTIVE_RELAXATION_PERCENT + ((highReferenceScaled % 100U) * HGA_ADAPTIVE_RELAXATION_PERCENT) / 100U;
    return static_cast<uint32_t>(highScaled) * lowReferenceScaled > static_cast<uint32_t>(lowScaled) * relaxed;
}

/**
 * @brief Egy dekódernek átadja a bitdöntést, és kezeli a kapott táviratot.
 * @param[in,out] decoder A kiválasztott párhuzamos dekóder.
 * @param bit Az átadandó soros bitdöntés.
 * @param now A feldolgozás monoton időpontja milliszekundumban.
 * @param[out] time Az ellenőrzött időtávirat; csak siker esetén módosul.
 * @return Igaz, ha a dekóder érvényes időtáviratot talált.
 */
bool HgaSignalDecoder::feed(HgaDecoder &decoder, bool bit, uint32_t now, HgaTime::Time &time) {
    HgaTime::Time candidate;
    const HgaDecodeResult result = decoder.push(bit, candidate, now);
#ifdef __DEBUG__
    if (result == HgaDecodeResult::BROADCAST_ADDRESS) {
        diagnostics_.broadcastAddress(decoder.broadcastControl(), decoder.broadcastLength(), now);
    } else if (result == HgaDecodeResult::BROADCAST) {
        diagnostics_.broadcast(decoder.broadcastControl(), decoder.broadcastData(), decoder.broadcastLength(), now);
    }
#endif
    if (result != HgaDecodeResult::TIME) {
        return false;
    }
#ifdef __DEBUG__
    diagnostics_.decoded(decoder.kind());
#endif
#if HGA_AUTO_TUNE_ENABLED
    tuner_.confirm();
#endif
#if HGA_AGC_ENABLED
    if (agcEnabled_) {
        agc_.noteValidFrame(candidate, now);
    }
#endif
    haveFrame_ = true;
    lastFrameMs_ = now;
    time = candidate;
    return true;
}

/**
 * @brief Feldolgoz egy ADC-mintát, és a párhuzamos dekóderekkel időtáviratot keres.
 *
 * A visszaadott távirat még nem jelent két külön vétellel megerősített időt.
 * @param sample Az ADC 0–255 közötti mintája.
 * @param now A feldolgozás monoton időpontja milliszekundumban.
 * @param[out] time Az ellenőrzött távirat ideje; csak siker esetén módosul.
 * @return Igaz, ha legalább egy dekóder érvényes időtáviratot talált.
 */
bool HgaSignalDecoder::push(uint8_t sample, uint32_t now, HgaTime::Time &time) {
#if HGA_AGC_ENABLED
    if (agcEnabled_) {
        agc_.noteSample(sample);
    }
#endif
    int32_t low;
    int32_t high;
    if (!goertzel_.push(sample, low, high)) {
        return false;
    }
    lowEnergy_ = low;
    highEnergy_ = high;
#if HGA_AUTO_TUNE_ENABLED
    if (tuner_.push(goertzel_, now, haveFrame_, lastFrameMs_)) {
        lowFrequency_ = tuner_.lowFrequency();
        goertzel_.setLowFrequency(lowFrequency_);
        reset();
        return false;
    }
#endif
    if (++carrierTick_ == 8) {
        carrierTick_ = 0;
        uint32_t acEnergy;
        if (goertzel_.acEnergy(acEnergy)) {
#ifdef __DEBUG__
            diagnostics_.energy(low, high, acEnergy);
#endif
            const bool hadCarrier = carrierPresent_;
            carrierPresent_ = carrierDetector_.push(low, high, acEnergy);
            if (hadCarrier && !carrierPresent_) {
                quality_.reset();
            }
            quality_.push(low, high, acEnergy);
#if HGA_AGC_ENABLED
            const int32_t peak = low > high ? low : high;
            if (agcEnabled_ && agc_.update(peak > 0 ? (peak + 10U) / 20U : 0U, now)) {
                goertzel_.reset();
                lowReference_ = 0;
                highReference_ = 0;
            }
#endif
        }
    }

    const int32_t level = low > high ? low : high;
    bool fixed;
    bool adaptive;
    if (level < HGA_DECODER_ENERGY_THRESHOLD) {
        if (!signalPresent_) {
#ifdef __DEBUG__
            diagnostics_.decision(low, high, lowReference_, highReference_, lastAdaptive_, lastFixed_);
#endif
            return false;
        }
        if (++weakRun_ > 2) {
            adaptiveEarly_.reset();
            adaptiveNormal_.reset();
            fixedEarly_.reset();
            signalPresent_ = false;
#ifdef __DEBUG__
            diagnostics_.decision(low, high, lowReference_, highReference_, lastAdaptive_, lastFixed_);
#endif
            return false;
        }
        fixed = lastFixed_;
        adaptive = lastAdaptive_;
    } else {
        weakRun_ = 0;
        signalPresent_ = true;
        updateReferences(low, high);
        fixed = high > low - low / 3;
        adaptive = adaptiveDecision(low, high);
        lastFixed_ = fixed;
        lastAdaptive_ = adaptive;
    }

#ifdef __DEBUG__
    diagnostics_.decision(low, high, lowReference_, highReference_, adaptive, fixed);
#endif
    HgaTime::Time candidate;
    bool found = feed(adaptiveEarly_, !adaptive, now, candidate);
    if (found) {
        time = candidate;
    }
    if (feed(adaptiveNormal_, !adaptive, now, candidate)) {
        if (!found) {
            time = candidate;
        }
        found = true;
    }
    if (feed(fixedEarly_, !fixed, now, candidate)) {
        if (!found) {
            time = candidate;
        }
        found = true;
    }
    return found;
}
