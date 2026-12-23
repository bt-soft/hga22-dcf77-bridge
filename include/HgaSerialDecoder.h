/**
 * @file HgaSerialDecoder.h
 * @brief Az FSK-döntésekből 200 Bd sebességű, 8E1 formátumú bájtokat dekódol.
 */
#pragma once

#include <stdint.h>

/**
 * @brief Az FSK-döntésekből 200 Bd sebességű, 8E1 formátumú bájtokat dekódol.
 *
 * Bitenként négy frekvenciadöntést vár, azaz a döntések névleg 1,25 ms
 * távolságra vannak. Ellenőrzi a startbitet, a páros paritást és a stopbitet.
 */
class HgaSerialDecoder {
  public:
    /**
     * @brief Inicializálja a soros dekódert.
     * @param earlySampling Igaz esetén a mintavételezés egy döntéssel korábbi.
     */
    explicit HgaSerialDecoder(bool earlySampling = false) : earlySampling_(earlySampling) {}

    /** @brief Eldobja a részlegesen vett bájtot és új startbitre vár. */
    void reset();

    /**
     * @brief Feldolgoz egy frekvenciadöntést a soros állapotgépben.
     *
     * @param bit Az aktuális döntés: igaz a magasabb, hamis az alacsonyabb frekvencia esetén.
     * @param[out] out Az elkészült bájt; csak siker esetén módosul.
     * @return Igaz, ha érvényes paritású és stopbitű bájt készült el.
     */
    bool push(bool bit, uint8_t &out);

    /**
     * @brief Jelzi, hogy egy soros bájt vétele folyamatban van-e.
     * @return Igaz, ha a dekóder már észlelt startbitet és még nem fejezte be a bájtot.
     */
    bool receiving() const { return state_ != 0; }

  private:
    uint8_t state_ = 0;     // Soros állapotgép aktuális állapota
    uint8_t wait_ = 0;      // Várakozási számláló a mintavételezéshez
    uint8_t value_ = 0;     // Az aktuális bájt értéke
    uint8_t parity_ = 0;    // Páros paritás számítása
    bool previous_ = false; // Az előző bit értéke
    bool earlySampling_;    // Az opcionális korábbi mintavételezés jelzője
};
