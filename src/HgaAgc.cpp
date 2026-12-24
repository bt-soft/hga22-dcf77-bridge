/**
 * @file HgaAgc.cpp
 * @brief Lépcsős automatikus erősítésszabályozás (AGC) az U1D fokozaton.
 *
 * Az U1D három AGC-ágát alacsony kimeneti szint vagy nagy impedancia vezérli.
 *
 * Négy különböző érvényes idő után eggyel kisebb fokozatot próbál ki.
 * Sikertelen próba esetén visszaáll az utolsó igazolt fokozatra.
 */

#include "HgaAgc.h"
#include <hardware/gpio.h>
#include "BoardPins.h"

/**
 * @brief A korábbi AGC-próbák és mérések törlésével újraszabályozást indít.
 *
 * A fokozatot megtartja, és az AGC-lábakat is annak megfelelően állítja be.
 */
void HgaAgc::restart() {
    const uint8_t gain = index_;
    *this = HgaAgc{};
    index_ = gain;
    applyGain(index_);
}

/**
 * @brief Beállítja a hardveres erősítési fokozatot.
 * @param index Az erősítési fokozat (0–7).
 */
void HgaAgc::applyGain(uint8_t index) {
    const uint8_t pins[] = {BoardPins::HGA_AGC_0, BoardPins::HGA_AGC_1, BoardPins::HGA_AGC_2};
    for (uint8_t bit = 0; bit < 3; ++bit) {
        gpio_set_dir(pins[bit], (index & (1U << bit)) != 0);
    }
}

/**
 * @brief Jelzi, hogy a dekóder érvényes időtáviratot fogadott.
 * @param received A dekódolt idő a párhuzamos dekóderek eredményeinek szűréséhez.
 * @param now A rendszeridő milliszekundumban.
 */
void HgaAgc::noteValidFrame(const HgaTime::Time &received, uint32_t now) {
    if (hasAcceptedTime_) {
        bool sameTelegram =
            received.year == lastAcceptedTime_.year && received.month == lastAcceptedTime_.month &&
            received.day == lastAcceptedTime_.day && received.hour == lastAcceptedTime_.hour &&
            received.minute == lastAcceptedTime_.minute && received.second == lastAcceptedTime_.second &&
            received.summerTime == lastAcceptedTime_.summerTime;
        if (sameTelegram || now - lastValidFrameMs_ < HGA_AGC_FRAME_DEDUPE_MS) {
            return;
        }
    }

    hasAcceptedTime_ = true;
    lastAcceptedTime_ = received;
    hasValidFrame_ = true;
    lastValidFrameMs_ = now;
    lastRecoveryMs_ = now;

    if (!lowerGainProbeStopped_ && validFramesAtGain_ < HGA_AGC_FRAMES_TO_PROBE) {
        ++validFramesAtGain_;
        if (validFramesAtGain_ >= HGA_AGC_FRAMES_TO_PROBE && index_ > 0) {
            probePending_ = true;
        }
    }

    if (probingLowerGain_ && validFramesAtGain_ >= HGA_AGC_FRAMES_TO_PROBE) {
        probingLowerGain_ = false;
    }
}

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
bool HgaAgc::update(uint32_t tonePower, uint32_t now) {
    uint8_t clips = clipCount_;
    clipCount_ = 0;

    // Váltás után kivárjuk a tranziens lecsengését; közben a mérések érvénytelenek.
    if (holdoff_ > 0) {
        --holdoff_;
        return false;
    }

    // Az első érvényes mérés beállítja az átlagot, utána exponenciális átlagolás következik.
    if (!averageValid_) {
        average_ = tonePower;
        averageValid_ = true;
    } else {
        average_ += (static_cast<int32_t>(tonePower) - average_) / HGA_AGC_AVERAGE_DIVISOR;
    }

    // Gyors reakció: túlvezérlés esetén azonnal csökkentjük az erősítést.
    // Ha egy kb. 10 ms-os időszakban legalább kettő van, az AGC lehetőség szerint csökkenti az erősítést.
    if (clips >= HGA_AGC_CLIP_LIMIT) {
        loudTicks_ = 0;
        quietTicks_ = 0;
        if (index_ > 0) {
            validFramesAtGain_ = 0;
            probePending_ = false;
            probingLowerGain_ = false;
            lowerGainProbeStopped_ = false;
            return step(-1);
        }
        probePending_ = false;
        probingLowerGain_ = false;
        lowerGainProbeStopped_ = true;
        return false;
    }

    // A kipróbált fokozaton négy külön időérték megerősítése után próbálunk lejjebb lépni.
    if (probePending_ && index_ > 0 && !lowerGainProbeStopped_) {
        probePending_ = false;
        probingLowerGain_ = true;
        validFramesAtGain_ = 0;
        return step(-1);
    }

    // Sikertelen próba esetén visszaállunk az előző, már igazolt fokozatra.
    if (probingLowerGain_ && now - lastValidFrameMs_ >= HGA_AGC_FRAME_LOSS_TIMEOUT_MS) {
        probingLowerGain_ = false;
        lowerGainProbeStopped_ = true;
        probePending_ = false;
        validFramesAtGain_ = 0;
        lastRecoveryMs_ = now;
        return step(+1);
    }

    // A célhang teljesítményének figyelése: hangos és csendes minták számlálása.
    if (average_ > HGA_AGC_HIGH_ENERGY && !hasValidFrame_) {
        ++loudTicks_;
        quietTicks_ = 0;
    } else if (average_ < HGA_AGC_LOW_ENERGY && !hasValidFrame_) {
        ++quietTicks_;
        loudTicks_ = 0;
    } else {
        loudTicks_ = 0;
        quietTicks_ = 0;
    }

    // A csökkentés gyorsabb (0,6 s), a növelés lassabb (2 s).
    if (loudTicks_ >= HGA_AGC_LOUD_TICKS && index_ > 0) {
        validFramesAtGain_ = 0;
        probePending_ = false;
        probingLowerGain_ = false;
        return step(-1);
    }

    // A csendes minták esetén növelhetjük az erősítést, ha nincs ismert jó fokozat.
    if (quietTicks_ >= HGA_AGC_QUIET_TICKS && index_ < HGA_AGC_MAX_GAIN_INDEX) {
        return step(+1);
    }

    // Vételkieséskor legfeljebb 30 másodpercenként keresünk nagyobb erősítéssel.
    if (hasValidFrame_ && now - lastRecoveryMs_ >= HGA_AGC_FRAME_LOSS_TIMEOUT_MS) {
        lastRecoveryMs_ = now;
        if (index_ < HGA_AGC_MAX_GAIN_INDEX) {
            validFramesAtGain_ = 0;
            probePending_ = false;
            probingLowerGain_ = false;
            lowerGainProbeStopped_ = false;
            return step(+1);
        }
    }
    return false;
}

/**
 * @brief Egy fokozatnyit változtat az erősítésen.
 * @param delta +1 vagy -1.
 * @return Mindig igaz.
 */
bool HgaAgc::step(int8_t delta) {
    index_ = index_ + delta;
    applyGain(index_);
    holdoff_ = HGA_AGC_HOLDOFF_TICKS;
    loudTicks_ = 0;
    quietTicks_ = 0;
    averageValid_ = false;
    return true;
}
