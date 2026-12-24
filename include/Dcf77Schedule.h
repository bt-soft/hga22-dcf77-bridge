/**
 * @file Dcf77Schedule.h
 * @brief A kísérleti adási ablak és a két adás közötti várakozás kezelése.
 */
#pragma once

#include "HgaTime.h"

/**
 * @brief Öt egymást követő DCF77-percet készít a vett HGA22-vevő időből.
 *
 * A vett HGA22-időből továbbfuttatja a dátumot és az időt, a hétköznapot,
 * valamint a nyáriidő-jelzőt. A jelenlegi európai óraátállást alkalmazza;
 * ismeretlen szökőmásodperc esetén a kockázatos időablakban tiltja az adást.
 */
class Dcf77Schedule {
  public:
    /** @brief Egy adási ablak teljes perceinek száma. */
    static constexpr uint8_t MINUTES = 5;

    /** @brief Egy perc másodperceinek száma. */
    static constexpr uint8_t SECONDS_PER_MINUTE = 60;

    /** @brief Az 59. másodpercben nincs adatimpulzus, ezért ennyi bit készül. */
    static constexpr uint8_t FRAME_BITS = SECONDS_PER_MINUTE - 1U;

    /**
     * @brief Összeállítja a teljes, ötperces adási ablakot.
     *
     * Az indulás egész percre essen. A HGA22-től kapott időt és hétköznapot
     * használja. Az A1 bitet az európai óraátállás előtt beállítja; az A2
     * bit ismeretlen szökőmásodperc miatt nulla, a veszélyes ablak tiltott.
     * @param start Az első adási perc érvényes helyi kezdete.
     * @param[out] frames Az öt perc 59-59 adatbitje; hibánál nem használható.
     * @return Igaz, ha a kezdőidő és az összes következő perc kódolható.
     */
    static bool prepare(const HgaTime::Time &start, uint8_t (&frames)[MINUTES][FRAME_BITS]);

    /**
     * @brief Ellenőrzi, hogy az ötperces adás elkerüli-e a lehetséges szökőmásodpercet.
     *
     * Minden UTC-hónapváltás előtti egy órát és az utána következő egy percet
     * védi; az eseményről nincs megbízható előrejelzés a HGA-időben.
     * @param start Az első adási perc érvényes helyi kezdete.
     * @return Igaz, ha az adási ablak nem érinti a védett időszakot.
     */
    static bool leapWindowClear(const HgaTime::Time &start);

  private:
    /**
     * @brief A helyi időből vizsgálja a UTC-hónapváltás körüli védett percet.
     * @param time Az érvényes helyi idő az aktuális nyáriidő-jelzővel.
     * @return Igaz, ha az adott UTC-perc a védett időszakban van.
     */
    static bool isLeapGuardedMinute(const HgaTime::Time &time);
};

/**
 * @brief Indulástól, majd az adások végétől számolja a következő adás idejét.
 *
 * A kézi leállítást is adásvégnek tekinti, ha a vétel már szünetelt.
 * A ki- és bekapcsolás nem törli a már megkezdett várakozást.
 */
class Dcf77Interval {
  public:
    /**
     * @brief Az eszköz indulásától indítja az első adás előtti várakozást.
     * @param nowMs Az indulás monoton ideje milliszekundumban.
     * @param minutes A kívánt várakozás percben.
     */
    void begin(uint32_t nowMs, uint8_t minutes) {
        hasReference_ = true;
        referenceMs_ = nowMs;
        update(minutes, nowMs);
    }

    /**
     * @brief Feljegyzi egy ténylegesen elkezdett adás végét, és elindítja a várakozást.
     * @param nowMs Az adás leállításának észlelési ideje monoton milliszekundumban.
     * @param minutes A kívánt adás utáni várakozás percben.
     */
    void finish(uint32_t nowMs, uint8_t minutes) {
        hasReference_ = true;
        referenceMs_ = nowMs;
        update(minutes, nowMs);
    }

    /**
     * @brief Az aktuális időközből és az indulásból vagy az adásvégből számol.
     *
     * Már eltelt várakozás esetén az adás azonnal előkészíthető, a többi
     * indítási feltétel teljesülése mellett.
     * @param minutes A kívánt adás utáni várakozás percben.
     * @param nowMs Az aktuális monoton idő milliszekundumban.
     */
    void update(uint8_t minutes, uint32_t nowMs) {
        constexpr uint32_t MILLISECONDS_PER_MINUTE = 60U * 1000U;
        const uint32_t intervalMs = static_cast<uint32_t>(minutes) * MILLISECONDS_PER_MINUTE;
        nextStartMs_ = hasReference_ && nowMs - referenceMs_ < intervalMs ? referenceMs_ + intervalMs : nowMs;
    }

    /**
     * @brief A következő adás előkészítésének legkorábbi idejét adja vissza.
     * @return Az időpont monoton milliszekundumban.
     */
    uint32_t nextStartMs() const { return nextStartMs_; }

  private:
    bool hasReference_ = false; // Van már indulási vagy adásvégi időpont.
    uint32_t referenceMs_ = 0;  // Az indulás vagy a legutóbbi adásvég ideje.
    uint32_t nextStartMs_ = 0;  // A várakozás lejáratának ideje.
};
