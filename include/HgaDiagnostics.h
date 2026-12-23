/**
 * @file HgaDiagnostics.h
 * @brief A Nano vevőjével összevethető jelfeldolgozási mérőszámok.
 */
#pragma once

#include <stdint.h>

#include "HgaDecoder.h"

/**
 * @brief Egy jelentési időszak mérései és az összesített dekóderszámlálók.
 */
struct HgaDiagnosticsData {
    int32_t lowMax = 0;
    int32_t highMax = 0;
    uint32_t acMax = 0;
    uint32_t lowReference = 0;
    uint32_t highReference = 0;
    uint32_t decoded[3] = {};
    uint32_t broadcastAddresses = 0;
    uint32_t broadcastDropped = 0;
    uint16_t disagreements = 0;
    uint16_t weakWindows = 0;
    uint8_t ratioMin = 100;
    uint8_t ratioMax = 0;
    uint8_t qualityMin = 100;
    uint8_t qualityMax = 0;
    bool hasRatio = false;
    bool hasQuality = false;
};

/**
 * @brief Egy érvényes, legfeljebb 16 adatbájtos broadcast-keret másolata.
 */
struct HgaBroadcast {
    uint8_t control = 0;
    uint8_t length = 0;
    uint8_t data[16] = {};
};

/**
 * @brief A vétel közben nem blokkolva gyűjti a diagnosztikai adatokat.
 *
 * A példány minden metódusát ugyanazon a magon kell hívni.
 */
class HgaDiagnostics {
  public:
    /**
     * @brief Feldolgoz egy névleg 10 ms-onként előálló energiabecslést.
     * @param low Az alsó hang energiája.
     * @param high A felső hang energiája.
     * @param ac Az ablak teljes váltakozó energiája.
     */
    void energy(int32_t low, int32_t high, uint32_t ac);

    /**
     * @brief Időszakosan rögzíti a dekóderdöntések és referenciák állapotát.
     * @param low Az alsó hang energiája.
     * @param high A felső hang energiája.
     * @param lowReference Az alsó hang referenciája.
     * @param highReference A felső hang referenciája.
     * @param adaptive Az adaptív döntés.
     * @param fixed A rögzített döntés.
     */
    void decision(int32_t low, int32_t high, uint32_t lowReference, uint32_t highReference, bool adaptive, bool fixed);

    /**
     * @brief Növeli az adott dekóder érvényes időeredményeinek számlálóját.
     * @param kind Az eredményt adó dekóder azonosítója.
     */
    void decoded(HgaDecoderKind kind);

    /**
     * @brief Megszámolja a három dekóder között deduplikált broadcast-címeket.
     * @param control A keret vezérlőbájtja.
     * @param length Az adatmező hossza.
     * @param now Az aktuális monoton idő milliszekundumban.
     */
    void broadcastAddress(uint8_t control, uint8_t length, uint32_t now);

    /**
     * @brief Egy érvényes broadcast-keretet a nem blokkoló napló számára eltárol.
     * @param control A keret vezérlőbájtja.
     * @param data A keret adatmezője.
     * @param length Az adatmező 0–16 közötti hossza.
     * @param now Az aktuális monoton idő milliszekundumban.
     */
    void broadcast(uint8_t control, const uint8_t *data, uint8_t length, uint32_t now);

    /**
     * @brief Átveszi az egy várakozó broadcast-keretet.
     * @param[out] message A másolt keret, csak sikeres átvétel esetén módosul.
     * @return Igaz, ha volt várakozó keret.
     */
    bool takeBroadcast(HgaBroadcast &message);

    /**
     * @brief Átveszi és újraindítja az időszakos diagnosztikai méréseket.
     * @return Az időszak értékei és az indulás óta összesített számlálók.
     */
    HgaDiagnosticsData take();

  private:
    HgaDiagnosticsData data_;        // Az időszakos diagnosztikai adatok tárolása.
    HgaBroadcast pending_;           // A várakozó broadcast-keret.
    HgaBroadcast lastBroadcast_;     // Az utolsó átvett broadcast-keret.
    uint32_t lastBroadcastMs_ = 0;   // Az utolsó broadcast-keret ideje milliszekundumban.
    uint32_t lastAddressMs_ = 0;     // Az utolsó broadcast-cím ideje milliszekundumban.
    uint8_t lastAddressControl_ = 0; // Az utolsó broadcast-cím vezérlőbájtja.
    uint8_t lastAddressLength_ = 0;  // Az utolsó broadcast-cím adatmezőjének hossza.
    uint8_t energyTick_ = 0;         // Az energia mérések számlálója.
    uint8_t decisionTick_ = 0;       // A döntés mérések számlálója.

    bool broadcastPending_ = false; // Van várakozó broadcast-keret.
    bool haveBroadcast_ = false;    // Van átvett broadcast-keret.
    bool haveAddress_ = false;      // Van átvett broadcast-cím.
};
