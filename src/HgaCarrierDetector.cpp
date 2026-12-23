/**
 * @file HgaCarrierDetector.cpp
 *
 * @brief A vivőjel észlelése.
 *  Amikor a rendszer nem továbbít felhasználói adatokat (üresjáratban/szünetekben van),
 *  nem a frekvenciáját változtatja meg, hanem időszinkronizációs jeleket (időkódot) sugároz 12–15 másodpercenként.
 *
 * A spektrum-megfigyelés szerint a nyugalmi vivő 135,43 kHz; a táviratok alatt a jel 135,77 kHz-re tér ki.
 * Ezért a nyugalmi "sípolás" az FSK alacsonyabb frekvenciájának felel meg.
 * Ezt a sípolást figyeljük a "vivőjel" észlelése során.
 *
 */
#include "HgaCarrierDetector.h"

/**
 * @brief Feldolgozza a vételjelzést a bemeneti jelek alapján.
 *
 * @param low Az alsó frekvencia komponens energiája.
 * @param high A felső frekvencia komponens energiája.
 * @param acEnergy Az ablak teljes váltakozó energiája.
 * @return Igaz, ha a vételjelzés aktív, hamis egyébként.
 */
bool HgaCarrierDetector::push(int32_t low, int32_t high, uint32_t acEnergy) {

    // A vételjelzéshez a csúcsértéket és a teljes ablak váltakozó energiáját hasonlítjuk össze.
    int32_t peak = low > high ? low : high;

    // A vételjelzéshez a csúcsértéket és a teljes ablak váltakozó energiáját hasonlítjuk össze.
    bool detected = peak >= 200 && peak * 10UL >= acEnergy * 25UL;

    // A vételjelzéshez a csúcsértéket és a teljes ablak váltakozó energiáját hasonlítjuk össze.
    if (detected) {
        misses_ = 0;

        // Ha észleltük a frekvenciát, a hiányokat nullázzuk.
        if (hits_ < 3) {
            ++hits_;
        }

        // Ha a találatok száma elérte a küszöböt, a vételjelzés aktív lesz.
        if (hits_ == 3) {
            present_ = true;
        }

    } else { // Ha nem észleltük a frekvenciát, a találatokat nullázzuk és a hiányokat növeljük.
        hits_ = 0;

        // Ha a frekvencia nem észlelhető, növeljük a hiányok számát.
        if (present_ && ++misses_ >= 100) {
            present_ = false;
            misses_ = 0;
        }
    }

    return present_;
}
