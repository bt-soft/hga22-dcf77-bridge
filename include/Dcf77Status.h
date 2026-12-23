/**
 * @file Dcf77Status.h
 * @brief A DCF77-adás és várakozás kijelzéshez szükséges állapotai.
 */
#pragma once

#include <stdint.h>

/**
 * @brief A DCF77-adás kijelzett állapota.
 */
enum class Dcf77State : uint8_t {
    OFF,          // Az adás nincs engedélyezve.
    ERROR,        // Az adó vagy a keret előkészítése hibás.
    STARTING,     // Az adó a perchatárra vár.
    TRANSMITTING, // Az adási ablak folyamatban van.
    INTERVAL,     // Még nem telt le a beállított adási időköz.
    LEAP_GUARD,   // A lehetséges szökőmásodperc miatt az adás szünetel.
    WAITING       // Az adó a többi indítási feltételre vár.
};

/**
 * @brief Az adó kijelzett állapotának megállapításához szükséges adatok.
 */
struct Dcf77StatusInput {
    bool enabled;         // A felhasználó engedélyezte az adást.
    bool error;           // Az adó vagy a keret előkészítése hibás.
    bool active;          // Az adó működik vagy a kezdő perchatárra vár.
    uint16_t progress;    // Az aktuális adás feldolgozott másodpercpozíciói.
    uint32_t nowMs;       // Az aktuális monoton idő milliszekundumban.
    uint32_t nextStartMs; // A következő adás legkorábbi kezdete milliszekundumban.
    bool leapGuard;       // A lehetséges szökőmásodperc gátolja az adásindítást.
};

/**
 * @brief Az adás kijelzendő állapota és az időközből hátralévő idő.
 */
struct Dcf77Status {
    Dcf77State state;          // Az adás kijelzett állapota.
    uint32_t remainingSeconds; // Az időközből felfelé kerekítve hátralévő másodpercek.
};

/**
 * @brief Összefoglalja az adási állapotot és a hátralévő időközt.
 *
 * Az időköz lejárta után az egyéb indítási feltételeket összevont
 * várakozási állapot jelzi. A hiba elsőbbséget élvez a többi állapottal szemben.
 * @param input A vevőmag által egy időpontban összegyűjtött állapotadatok.
 * @return Az állapot és az időközből hátralévő másodpercek.
 */
inline Dcf77Status dcf77Status(const Dcf77StatusInput &input) {

    constexpr uint32_t MILLISECONDS_PER_SECOND = 1000U;

    Dcf77Status result = {Dcf77State::WAITING, 0};

    if (input.error) {
        result.state = Dcf77State::ERROR;

    } else if (!input.enabled) {
        result.state = Dcf77State::OFF;

    } else if (input.active) {
        result.state = input.progress ? Dcf77State::TRANSMITTING : Dcf77State::STARTING;

    } else {
        const bool intervalPending = static_cast<int32_t>(input.nowMs - input.nextStartMs) < 0;
        if (intervalPending) {
            const uint32_t remainingMs = input.nextStartMs - input.nowMs;
            result.remainingSeconds = (remainingMs + MILLISECONDS_PER_SECOND - 1U) / MILLISECONDS_PER_SECOND;
            result.state = Dcf77State::INTERVAL;
        } else if (input.leapGuard) {
            result.state = Dcf77State::LEAP_GUARD;
        }
    }
    return result;
}

/**
 * @brief A naplóban és kijelzőn használható ékezet nélküli állapotnevet adja.
 * @param state Az adás vagy várakozás megjelenítendő állapota.
 * @return Statikus, nullával lezárt állapotnév.
 */
inline const char *dcf77StateName(Dcf77State state) {
    switch (state) {
        case Dcf77State::OFF:
            return "KI";
        case Dcf77State::ERROR:
            return "HIBA";
        case Dcf77State::STARTING:
            return "INDUL";
        case Dcf77State::TRANSMITTING:
            return "ADAS";
        case Dcf77State::INTERVAL:
            return "IDOKOZ";
        case Dcf77State::LEAP_GUARD:
            return "SZOKOMP";
        case Dcf77State::WAITING:
            return "VARAKOZAS";
    }
    return "ALLAPOT_HIBA";
}
