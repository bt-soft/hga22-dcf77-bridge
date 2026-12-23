/**
 * @file Dcf77Transmitter.h
 * @brief Kísérleti DCF77 PWM-vivő és hardveres impulzusidőzítés.
 */
#pragma once

#include "Dcf77Schedule.h"
#include <stdint.h>

/**
 * @brief Egyetlen, a Pico 0. core által vezérelt kísérleti DCF77-adó.
 *
 * A vivőt PWM, a szintváltásokat hardveres riasztás állítja elő. A forrásidő
 * megbízhatóságát és az adás engedélyezését a hívó vizsgálja.
 */
class Dcf77Transmitter {
  public:
    /**
     * @brief Alacsony szintre állítja a kimenetet és lefoglal egy hardveres riasztást.
     *
     * Az inicializálás nem indít adást. A metódus a 0. magon, egyetlen
     * adópéldányhoz hívható.
     * @return Igaz, ha szabad riasztás van és a PWM-periódus megfelelő.
     */
    bool begin();

    /**
     * @brief Egy egész perc kezdetére öt előre ellenőrzött keretet ütemez.
     * @param startUs Az első másodperchatár jövőbeli, monoton ideje mikroszekundumban.
     * @param frames Az öt adási perc előre elkészített 59-59 bitje; a metódus másolatot készít.
     * @param startGuard A perchatáron, megszakításban hívott ellenőrző és
     *        átkapcsoló függvény. A paramétere az utolsó kísérletnél igaz;
     *        hamis visszatérésnél a vivő nem indul el.
     * @return Igaz, ha az adó inicializált, nem aktív és az első időpont ütemezése sikerült.
     */
    bool start(uint64_t startUs, const uint8_t (&frames)[Dcf77Schedule::MINUTES][Dcf77Schedule::FRAME_BITS], bool (*startGuard)(bool finalAttempt));

    /**
     * @brief Azonnal leállítja az időzítőt és alacsonyra állítja a kimenetet.
     */
    void stop();

    /**
     * @brief Az adási ablak és az arra várakozás állapotát adja vissza.
     * @return Igaz, ha az adás még tart vagy az első perchatárra vár.
     */
    bool active() const { return active_; }

    /**
     * @brief Jelzi az ütemezési hibát vagy a riasztás túl késői kiszolgálását.
     * @return Igaz, ha az adás időzítési hiba miatt szakadt meg.
     */
    bool error() const { return error_; }

    /**
     * @brief Az aktuális ablakban már feldolgozott másodpercpozíciók száma.
     * @return A pozíciók száma 0 és 300 között.
     */
    uint16_t progress() const { return second_; }

  private:
    /**
     * @brief A hardveres riasztás továbbítása az egyetlen adópéldánynak.
     * @param alarm A Pico SDK által megadott riasztásszám.
     */
    static void alarmCallback(unsigned int alarm);

    /**
     * @brief Egy másodperchatárt vagy az amplitúdócsökkentés végét kezeli.
     */
    void onAlarm();

    /**
     * @brief A következő abszolút időpont ütemezése; hiba esetén leáll.
     * @param targetUs A következő esemény monoton ideje mikroszekundumban.
     */
    void schedule(uint64_t targetUs);

    static Dcf77Transmitter *instance_;
    uint8_t frames_[Dcf77Schedule::MINUTES][Dcf77Schedule::FRAME_BITS] = {}; // Az előre elkészített adási keretek tárolása.
    int alarm_ = -1;                                                         // Az aktuális riasztás azonosítója.
    uint16_t period_ = 0;                                                    // A PWM-periódus hossza.
    volatile uint16_t second_ = 0;                                           // Az aktuális másodpercpozíció az ablakban.
    uint64_t boundaryUs_ = 0;                                                // A következő perchatár monoton ideje mikroszekundumban.
    uint64_t eventUs_ = 0;                                                   // A következő esemény monoton ideje mikroszekundumban.
    bool (*startGuard_)(bool finalAttempt) = nullptr;                        // Az ellenőrző és átkapcsoló függvény.
    volatile bool active_ = false;                                           // Az adás aktív állapota.
    volatile bool error_ = false;                                            // Az adás hibás állapota.
    bool boundary_ = true;                                                   // A perchatár állapota.
};
