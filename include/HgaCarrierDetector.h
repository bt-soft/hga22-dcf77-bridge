/**
 * @file HgaCarrierDetector.h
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
#pragma once

#include <stdint.h>

/**
 * @brief A két keresett FSK-frekvencia körüli tartós vételt vizsgálja.
 *
 * A Goertzel-energiát a teljes ablak váltakozó energiájához viszonyítja.
 * A bemeneteket 10 ms-onként várja. Egy közeli frekvenciájú tartós zavar
 * önmagában nem különböztethető meg a vivőtől.
 */
class HgaCarrierDetector {

  public:
    /**
     * @brief Elveti a vételjelzést és a hozzá tartozó időzítést.
     */
    void reset() {
        hits_ = misses_ = 0;
        present_ = false;
    }

    /**
     * @brief Egy frekvenciaelemzés alapján frissíti a vételjelzést.
     *
     * @param low Az alsó frekvencia relatív energiája.
     * @param high A felső frekvencia relatív energiája.
     * @param acEnergy A teljes ablak váltakozó energiája.
     * @return Az aktuális, hiszterézissel kezelt vételjelzés.
     */
    bool push(int32_t low, int32_t high, uint32_t acEnergy);

  private:
    uint8_t hits_ = 0, misses_ = 0; // A találatok és hiányok száma.
    bool present_ = false;          // A vételjelzés állapota.
};
