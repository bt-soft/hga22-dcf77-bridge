/**
 * @file HgaAutoTuner.cpp
 *
 * @brief Az automatikus Goertzel hangolás kezelése, az eltérő Nano keverőfrekvenciák okozta hasznos jel frekvenciák azonosítása és a legesélyesebb alapfrekvencia kiválasztása.
 *
 */

#include "HgaAutoTuner.h"

#if HGA_AUTO_TUNE_ENABLED
/**
 * @brief Ellenőrzi, hogy az automatikus hangolás keresési állapotban van-e.
 * @param now Az aktuális idő milliszekundumban.
 * @param haveTime Van-e érvényes időadat.
 * @param lastFrameMs Az utolsó időtávirat időpontja milliszekundumban.
 * @return Igaz, ha a keresés engedélyezett.
 */
bool HgaAutoTuner::searching(uint32_t now, bool haveTime, uint32_t lastFrameMs) const {
    return !calibrationLocked_ && (mustSearch_ || !(haveTime && now - lastFrameMs < 30000UL)) && !(!haveTime && now < 12000UL) && !(attempted_ && now - lastAttemptMs_ < 15000UL);
}

/**
 * @brief Betölti és rögzíti a korábban igazolt hangolást.
 * @param lowFrequency Az alsó frekvencia Hz-ben.
 */
void HgaAutoTuner::loadCalibration(uint16_t lowFrequency) {
    lowFrequency_ = lowFrequency;
    lastConfirmedFrequency_ = lowFrequency;
    hasConfirmedFrequency_ = true;
    confirmed_ = true;
    calibrationLocked_ = true;
    resetScan();
}
/**
 * @brief Egy dekódolt időtávirat alapján igazolja és rögzíti az aktuális hangolást.
 *
 * Ez a frekvencia igazolása, nem a két külön táviratot igénylő időmegerősítés.
 */
void HgaAutoTuner::confirm() {
    if (mustSearch_) {
        return;
    }
    lastConfirmedFrequency_ = lowFrequency_;
    hasConfirmedFrequency_ = true;
    confirmed_ = true;
    calibrationLocked_ = true;
    resetScan();
}

/**
 * @brief Újraindítja a pásztázási számlálókat a beállított frekvencia megtartásával.
 */
void HgaAutoTuner::resetScan() {
    tick_ = 0;
    index_ = 0;
    sweep_ = 0;
}

/**
 * @brief Törli a keresés előzményeit és feloldja a frekvencia zárolását.
 *
 * A következő zárolás előtt legalább egy teljes keresési kísérletet követel,
 * akkor is, ha időközben már újabb időtávirat érkezik.
 */
void HgaAutoTuner::restartSearch() {
    *this = HgaAutoTuner{};
    mustSearch_ = true;
}

/**
 * @brief Feldolgozza a Goertzel eredményét és frissíti az automatikus hangolás állapotát
 * @param goertzel A Goertzel objektum, amely az aktuális frekvencia komponenseket tartalmazza
 * @param now Az aktuális idő milliszekundumban
 * @param haveTime Jelzi, hogy van-e rendelkezésre álló idő
 * @param lastFrameMs Az utolsó keret ideje milliszekundumban
 * @return Igaz, ha az alsó frekvencia megváltozott, hamis egyébként.
 */
bool HgaAutoTuner::push(const HgaGoertzel &goertzel, uint32_t now, bool haveTime, uint32_t lastFrameMs) {

    // A kipróbált frekvenciapár csak akkor maradjon aktív,
    // ha 30 másodpercen belül újra igazolódik.
    if (!confirmed_                                           // Ha az aktuális hangolás nincs megerősítve
        && attempted_                                         // Ha történt már hangolási kísérlet
        && lowFrequency_ != lastConfirmedFrequency_           // Ha az aktuális alsó frekvencia eltér az utoljára igazolttól
        && now - lastAttemptMs_ >= HGA_TUNER_TRIAL_TIMEOUT_MS // Ha a próbálkozási időkorlát lejárt
    ) {
        lowFrequency_ = lastConfirmedFrequency_;
        confirmed_ = hasConfirmedFrequency_;
        lastAttemptMs_ = now;
        resetScan();
        return true;
    }

    // Ellenőrizzük, hogy az automatikus hangolás keresési állapotban van-e
    if (!searching(now, haveTime, lastFrameMs)) {
        return false;
    }

    // Ritkább pásztázással a mintavételi feldolgozásnak maradjon elég ideje.
    if (++tick_ < 33) {
        return false;
    }
    tick_ = 0;

    // A bin pontszáma: a hang részaránya az ablak teljes váltakozó energiájában
    uint16_t score = 0;
    uint32_t ac;
    if (coefficientIndex_ != index_) {
        coefficientIndex_ = index_;
        probeCoefficient_ = HgaGoertzel::coefficient(HGA_TUNER_MIN_FREQUENCY + index_ * HGA_TUNER_FREQUENCY_STEP);
    }
    int32_t energy = goertzel.probe(probeCoefficient_);
    if (goertzel.acEnergy(ac) && energy >= 200 && ac > 0) {
        uint32_t value = energy / ((ac >> 7) + 1U);
        score = value > 65535UL ? 65535 : value;
    }

    // A binenkénti minimumot tartjuk meg: csak a folyamatosan jelen lévő (nyugalmi) hang marad magas,
    // a csak időnként megszólaló felső hang minimuma alacsony lesz.
    if (sweep_ == 0 || score < minScore_[index_]) {
        minScore_[index_] = score;
    }

    // Ellenőrizzük, hogy az összes bin feldolgozása megtörtént-e
    if (++index_ < HGA_TUNER_BIN_COUNT) {
        return false;
    }
    index_ = 0;

    if (++sweep_ < HGA_TUNER_SWEEP_COUNT) {
        return false;
    }

    sweep_ = 0;

    // A legstabilabb csúcs megkeresése
    uint8_t peak = 0;
    for (uint8_t i = 1; i < HGA_TUNER_BIN_COUNT; ++i) {
        if (minScore_[i] > minScore_[peak]) {
            peak = i;
        }
    }
    // Ha a csúcs nem éri el a minimum küszöböt, nem folytatjuk a hangolást.
    if (minScore_[peak] < HGA_AUTO_TUNE_SCORE_THRESHOLD) {
        return false;
    }

    // Parabolikus interpoláció a két szomszédos bin alapján (csak belső csúcsnál)
    int16_t offset = 0;
    if (peak > 0 && peak + 1 < HGA_TUNER_BIN_COUNT) {
        int32_t left = minScore_[peak - 1];
        int32_t center = minScore_[peak];
        int32_t right = minScore_[peak + 1];
        int32_t denominator = left - 2 * center + right;
        if (denominator < 0) {
            offset = 25 * (left - right) / denominator;
            if (offset > 25) {
                offset = 25;
            } else if (offset < -25) {
                offset = -25;
            }
        }
    }

    // A nyugalmi hang az alsó frekvencia, a felső hang a beállított frekvenciaeltolással adódik.
    uint16_t newLow = HGA_TUNER_MIN_FREQUENCY + peak * HGA_TUNER_FREQUENCY_STEP + offset;
    lastAttemptMs_ = now;
    attempted_ = true;
    mustSearch_ = false;

    // Ha a hangolás alig változna, nem állítjuk újra a szűrőket
    if (distance(newLow, lowFrequency_) <= 10) {
        return false;
    }
    lowFrequency_ = newLow;
    confirmed_ = false;
    return true;
}
#endif
