/**
 * @file HgaTimeConfirmation.cpp
 * @brief A HGA-időeredmények deduplikálása és következetesség-vizsgálata.
 */
#include "HgaTimeConfirmation.h"

namespace {
constexpr uint64_t MAX_AGE_MS = 3600000;
constexpr uint64_t MIN_DISTINCT_INTERVAL_MS = 1000;
constexpr uint32_t ALLOWED_DIFFERENCE_MS = 500;

/**
 * @brief Ellenőrzi a vett helyi dátum és idő mezőinek tartományát.
 * @param time A távirat dátuma, ideje és hétköznapja.
 * @return Igaz, ha a dátum és valamennyi időmező a támogatott tartományba esik.
 */
bool validTime(const HgaTime &time) {
    return time.year >= 2000 && time.year <= 2099 && time.month >= 1 && time.month <= 12 && time.day >= 1 && time.day <= hgaDaysInMonth(time.year, time.month) && time.weekday >= 1 && time.weekday <= 7 &&
           time.hour <= 23 && time.minute <= 59 && time.second <= 59 && time.millisecond <= 999;
}

/**
 * @brief Legfeljebb néhány órával továbbfuttatja a vett helyi időt.
 *
 * Éjfélkor a dátumot és az adótól kapott hétköznapot együtt lépteti.
 * A nyáriidő-jelzőt nem változtatja.
 * @param[in,out] time Az érvényes helyi dátum és idő, amelyet módosít.
 * @param elapsedMs A hozzáadandó idő milliszekundumban, legfeljebb 7200500.
 */
void advanceTime(HgaTime &time, uint32_t elapsedMs) {
    uint32_t dayMs = static_cast<uint32_t>(time.hour) * 3600000U + static_cast<uint32_t>(time.minute) * 60000U + static_cast<uint32_t>(time.second) * 1000U + time.millisecond + elapsedMs;
    if (dayMs >= 86400000U) {
        dayMs -= 86400000U;
        time.hour = 23;
        time.minute = 59;
        time.second = 59;
        hgaAdvanceSecond(time);
    }
    time.hour = static_cast<uint8_t>(dayMs / 3600000U);
    time.minute = static_cast<uint8_t>((dayMs / 60000U) % 60U);
    time.second = static_cast<uint8_t>((dayMs / 1000U) % 60U);
    time.millisecond = static_cast<uint16_t>(dayMs % 1000U);
}

/**
 * @brief Összehasonlít két helyi dátumot és időt a hétköznap újraszámítása nélkül.
 * @param first Az első dátum és idő.
 * @param second A második dátum és idő.
 * @return Negatív, nulla vagy pozitív érték az időpontok sorrendje szerint.
 */
int compareTime(const HgaTime &first, const HgaTime &second) {
    if (first.year != second.year) {
        return first.year < second.year ? -1 : 1;
    }
    if (first.month != second.month) {
        return first.month < second.month ? -1 : 1;
    }
    if (first.day != second.day) {
        return first.day < second.day ? -1 : 1;
    }
    if (first.hour != second.hour) {
        return first.hour < second.hour ? -1 : 1;
    }
    if (first.minute != second.minute) {
        return first.minute < second.minute ? -1 : 1;
    }
    if (first.second != second.second) {
        return first.second < second.second ? -1 : 1;
    }
    if (first.millisecond != second.millisecond) {
        return first.millisecond < second.millisecond ? -1 : 1;
    }
    return 0;
}

/**
 * @brief Megvizsgálja az időeltérést és a vett hétköznapok összhangját.
 * @param first Az első dátum és idő.
 * @param second A második dátum és idő.
 * @return Igaz, ha az eltérés legfeljebb 500 ms és a hétköznapok összhangban vannak.
 */
bool closeEnough(const HgaTime &first, const HgaTime &second) {
    HgaTime firstUpper = first;
    HgaTime secondUpper = second;
    advanceTime(firstUpper, ALLOWED_DIFFERENCE_MS);
    advanceTime(secondUpper, ALLOWED_DIFFERENCE_MS);
    if (compareTime(first, secondUpper) > 0 || compareTime(second, firstUpper) > 0) {
        return false;
    }
    if (first.year == second.year && first.month == second.month && first.day == second.day) {
        return first.weekday == second.weekday;
    }
    return compareTime(first, second) < 0 ? firstUpper.weekday == second.weekday : secondUpper.weekday == first.weekday;
}
} // namespace

/**
 * @brief Elveti a korábbi táviratot, a kijelzési jelöltet és a megerősítést.
 */
void HgaTimeConfirmation::reset() {
    haveCandidate_ = false;
    haveDisplayCandidate_ = false;
    confirmed_ = false;
    lastTime_ = {};
    lastReceivedMs_ = 0;
}

/**
 * @brief Mintavesztés után megszünteti a megerősítést és a függő összevetést.
 *
 * Az utolsó idő az eredeti lejáratig kijelzési jelölt marad; a következő
 * megerősítéshez ismét két külön, egymással összhangban álló távirat kell.
 */
void HgaTimeConfirmation::invalidateSynchronization() {
    haveCandidate_ = false;
    confirmed_ = false;
}

/**
 * @brief Ellenőrzi a megerősített idő egyórás érvényességi határát.
 * @param nowMs Az aktuális monoton idő milliszekundumban.
 * @return Igaz, ha az idő megerősített és az utolsó távirat legfeljebb egyórás.
 */
bool HgaTimeConfirmation::valid(uint64_t nowMs) const { return confirmed_ && nowMs >= lastReceivedMs_ && nowMs - lastReceivedMs_ <= MAX_AGE_MS; }

/**
 * @brief Ellenőrzi, hogy a megerősített idő utolsó távirata 30 másodpercnél frissebb-e.
 * @param nowMs Az aktuális monoton idő milliszekundumban.
 * @return Igaz, ha az idő érvényes és az utolsó távirat friss.
 */
bool HgaTimeConfirmation::recentlyConfirmed(uint64_t nowMs) const { return valid(nowMs) && nowMs - lastReceivedMs_ < 30000U; }

/**
 * @brief A megerősített időt az eltelt monoton idővel továbbfuttatja.
 *
 * Az európai óraátállást a kijelzett óra követi, szökőmásodpercet nem kezel.
 * @param nowMs Az aktuális monoton idő milliszekundumban.
 * @param[out] time A számított helyi dátum és idő; hiba esetén nem módosul.
 * @return Igaz, ha az idő megerősített, nem járt le és továbbfuttatható.
 */
bool HgaTimeConfirmation::clock(uint64_t nowMs, HgaTime &time) const {
    if (!valid(nowMs)) {
        return false;
    }
    return candidateClock(nowMs, time);
}

/**
 * @brief Kijelzéshez továbbfuttatja az utolsó ellenőrzött időjelöltet.
 *
 * A jelölt egyetlen táviratból, ellentmondás vagy mintavesztés után is
 * származhat; önmagában nem jogosít adásra. A továbbfutás legfeljebb egy óra.
 * @param nowMs Az aktuális monoton idő milliszekundumban.
 * @param[out] time A számított helyi dátum és idő; hiba esetén nem módosul.
 * @return Igaz, ha van még nem lejárt és továbbfuttatható időjelölt.
 */
bool HgaTimeConfirmation::candidateClock(uint64_t nowMs, HgaTime &time) const {
    if (!haveDisplayCandidate_ || nowMs < lastReceivedMs_ || nowMs - lastReceivedMs_ > MAX_AGE_MS) {
        return false;
    }
    HgaTime running = lastTime_;
    uint32_t elapsedMs = static_cast<uint32_t>(nowMs - lastReceivedMs_);
    if (hgaEuropeanDstAnnounced(running)) {
        constexpr uint32_t HOUR_MS = 3600000U;
        constexpr uint32_t MINUTE_MS = 60000U;
        constexpr uint32_t SECOND_MS = 1000U;
        const uint32_t toChange = HOUR_MS - static_cast<uint32_t>(running.minute) * MINUTE_MS -
                                  static_cast<uint32_t>(running.second) * SECOND_MS - running.millisecond;
        if (elapsedMs >= toChange) {
            advanceTime(running, toChange);
            if (running.summerTime) {
                running.hour = 2U;
                running.summerTime = false;
            } else {
                running.hour = 3U;
                running.summerTime = true;
            }
            elapsedMs -= toChange;
        }
    }
    advanceTime(running, elapsedMs);
    if (running.year > 2099) {
        return false;
    }
    time = running;
    return true;
}

/**
 * @brief Egy időtáviratot az előző külön távirathoz és az eltelt időhöz hasonlít.
 *
 * A nyáriidő-jelző két távirat között észlelt változásakor a köztük lévő
 * egyórás ugrást figyelembe veszi; az átállás időpontját nem számítja ki.
 * @param time Az ellenőrzött távirat helyi dátuma, ideje és nyáriidő-jelzője.
 * @param nowMs A távirat vételéhez tartozó monoton idő milliszekundumban.
 * @return Az összehasonlítás eredménye; hiba vagy ellentmondás megszünteti a megerősítést.
 */
HgaConfirmationResult HgaTimeConfirmation::accept(const HgaTime &time, uint64_t nowMs) {

    // Érvénytelen idő vagy a kijelző jelöltje későbbi, mint a mostani idő.
    if (!validTime(time) || (haveDisplayCandidate_ && nowMs < lastReceivedMs_)) {
        reset();
        return HgaConfirmationResult::INVALID;
    }

    // Ha nincs jelölt vagy a jelölt túl régi, frissítjük az állapotot az új távirattal.
    if (!haveCandidate_ || nowMs - lastReceivedMs_ > MAX_AGE_MS) {
        lastTime_ = time;
        lastReceivedMs_ = nowMs;
        haveCandidate_ = true;
        haveDisplayCandidate_ = true;
        confirmed_ = false;
        return HgaConfirmationResult::PENDING;
    }

    const uint64_t elapsed = nowMs - lastReceivedMs_;
    HgaTime expected = lastTime_;
    advanceTime(expected, static_cast<uint32_t>(elapsed));
    HgaTime received = time;
    if (lastTime_.summerTime != time.summerTime) {
        if (time.summerTime) {
            advanceTime(expected, 3600000U);
        } else {
            advanceTime(received, 3600000U);
        }
    }
    const bool consistentTime = closeEnough(expected, received);
    if (elapsed < MIN_DISTINCT_INTERVAL_MS && consistentTime) {
        return HgaConfirmationResult::DUPLICATE;
    }
    const bool consistent = elapsed >= MIN_DISTINCT_INTERVAL_MS && consistentTime;
    lastTime_ = time;
    lastReceivedMs_ = nowMs;
    confirmed_ = consistent;
    return consistent ? HgaConfirmationResult::CONFIRMED : HgaConfirmationResult::INCONSISTENT;
}
