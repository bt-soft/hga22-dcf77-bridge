/**
 * @file HgaSignalDecoder.h
 * @brief A Nano-vevő jelkiértékeléséből átvett HGA22-demodulátor.
 */
#pragma once

#include "HgaAgc.h"
#include "HgaAutoTuner.h"
#include "HgaCarrierDetector.h"
#include "HgaDecoder.h"
#include "HgaDiagnostics.h"
#include "HgaGoertzel.h"
#include "HgaSignalQuality.h"
#include "defines.h"

/**
 * @brief A 8 kHz-es, 8 bites mintákból ellenőrzött időtáviratokat keres.
 *
 * Három párhuzamos dekódert használ, ezért ugyanazon táviratról több
 * eredményt is szolgáltathat. A visszaadott idő még nincs két külön
 * távirattal megerősítve; semmiképp sem jogosít fel adásra.
 * A minták egyenletes időzítését és a mintavesztés jelzését a hívó biztosítja.
 */
class HgaSignalDecoder {
  public:
    /**
     * @brief Új mintát dolgoz fel és lehetőség szerint időtáviratot ad vissza.
     * @param sample Az ADC 0–255 közötti mintája.
     * @param now A minta feldolgozásához tartozó monoton idő milliszekundumban.
     * @param[out] time Az ellenőrzött távirat ideje, csak siker esetén módosul.
     * @return Igaz, ha valamelyik dekóder érvényes időtáviratot talált.
     */
    bool push(uint8_t sample, uint32_t now, HgaTime::Time &time);

    /**
     * @brief Mintavesztés után eldobja a részben feldolgozott adatokat.
     *
     * A frekvenciahangolás megmarad, de a függő hangolási keresés újraindul.
     */
    void reset();

    /**
     * @brief Futás közben kapcsolja az AGC-t; kikapcsolva maximális a fokozat.
     * @param enabled Igaz esetén a szabályozás működik.
     */
    void setAgcEnabled(bool enabled);

    /**
     * @brief Újraindítja az AGC-t és a részleges jelfeldolgozást.
     *
     * Megtartja az aktuális AGC-fokozatot, a futás közbeni AGC-beállítást
     * és a hangolási frekvenciát, de törli az előző AGC-próbákat.
     * Fordításkor letiltott AGC esetén csak a jelfeldolgozást állítja alaphelyzetbe.
     */
    void restartAgc();

    /**
     * @brief Feloldja az igazolt hangolást, és új frekvenciakeresést indít.
     */
    void restartTuning();

    /**
     * @brief A futás közbeni AGC-beállítást adja vissza.
     * @return Igaz, ha a szabályozás engedélyezett.
     */
    bool agcEnabled() const { return agcEnabled_; }

    /**
     * @brief Jelzi, hogy az aktuális hangolás alkalmas-e tartós mentésre.
     * @return Igaz, ha a kereső már külön távirattal igazolta a frekvenciát,
     *         vagy automatikus keresés nincs engedélyezve.
     */
    bool calibrationReady() const {
#if HGA_AUTO_TUNE_ENABLED
        return tuner_.confirmed();
#else
        return true;
#endif
    }

    /**
     * @brief Visszaadja a jelenleg használt alsó lekevert frekvenciát.
     * @return Az alsó frekvencia hertzben.
     */
    uint16_t lowFrequency() const { return lowFrequency_; }

#if HGA_TUNING_EEPROM_ENABLED
    /**
     * @brief Érvényes tárolt hangolást állít be az automatikus keresés előtt.
     * @param frequency Az alsó célfrekvencia hertzben.
     * @return Igaz, ha a frekvencia a támogatott tartományba esik.
     */
    bool loadCalibration(uint16_t frequency);
#endif

    /**
     * @brief Megadja a hangolás aktuális diagnosztikai állapotát.
     * @param now Az aktuális monoton idő milliszekundumban.
     * @return S: keresés, C: friss igazolás, P: próbálkozás, egyébként '-'.
     */
    char tuningStatus(uint32_t now) const;

    /**
     * @brief Kiolvassa a nyugalmi hang alapján becsült jel–zaj viszonyt.
     * @param[out] db A becsült dB-érték, csak sikeres kiolvasáskor módosul.
     * @return Igaz, ha van rendelkezésre álló becslés.
     */
    bool snr(int8_t &db) const { return quality_.estimate(db); }

#ifdef __DEBUG__
    /**
     * @brief Hozzáférést ad az ugyanazon a magon gyűjtött diagnosztikához.
     * @return A vevőhöz tartozó diagnosztikai adatgyűjtő.
     */
    HgaDiagnostics &diagnostics() { return diagnostics_; }
#endif

    /**
     * @brief Jelzi, hogy a három dekóder vételi szünetben van-e.
     * @param now Az aktuális monoton idő milliszekundumban.
     * @return Igaz, ha mindegyik dekóder bájt- és keretvétele szünetel.
     */
    bool idle(uint32_t now) const { return adaptiveEarly_.idle(now) && adaptiveNormal_.idle(now) && fixedEarly_.idle(now); }

    /**
     * @brief A legutóbb kiértékelt hangok relatív energiáját adja vissza.
     * @param[out] low Az alsó frekvencia energiája.
     * @param[out] high A felső frekvencia energiája.
     */
    void energies(int32_t &low, int32_t &high) const {
        low = lowEnergy_;
        high = highEnergy_;
    }

    /**
     * @brief Visszaadja az észlelt vivő és az AGC aktuális állapotát.
     * @param[out] carrier A hiszterézissel kezelt vivőjelzés.
     * @param[out] gain Az AGC fokozata; letiltott szabályozásnál a rögzített maximum.
     */
    void status(bool &carrier, uint8_t &gain) const {
        carrier = carrierPresent_;
#if HGA_AGC_ENABLED
        gain = agc_.gainIndex();
#else
        gain = HGA_AGC_MAX_GAIN_INDEX;
#endif
    }

  private:
    /**
     * @brief A két hang energiáját a saját csúcsértékeivel összehasonlítja.
     * @param low Az alsó frekvencia relatív energiája.
     * @param high A felső frekvencia relatív energiája.
     * @return Igaz, ha a felső hang a saját referenciaértékéhez képest erősebb.
     */
    bool adaptiveDecision(int32_t low, int32_t high) const;

    /**
     * @brief Frissíti a két hang lassan felejtő energiacsúcsát.
     * @param low Az alsó frekvencia relatív energiája.
     * @param high A felső frekvencia relatív energiája.
     */
    void updateReferences(int32_t low, int32_t high);

    /**
     * @brief Egy bitdöntést ad egy dekódernek, és kezeli az új időeredményt.
     * @param decoder A használandó párhuzamos dekóder.
     * @param bit Az aktuális soros bitdöntés.
     * @param now A döntéshez tartozó monoton idő milliszekundumban.
     * @param[out] time Az érvényes távirat ideje, csak siker esetén módosul.
     * @return Igaz, ha a dekóder érvényes időtáviratot talált.
     */
    bool feed(HgaDecoder &decoder, bool bit, uint32_t now, HgaTime::Time &time);

    HgaGoertzel goertzel_; // A Goertzel-algoritmus a két hang energiájának kiszámításához.
#if HGA_AUTO_TUNE_ENABLED
    HgaAutoTuner tuner_; // Az automatikus hangolás kezelése.
#endif
    HgaCarrierDetector carrierDetector_; // A vivőjel észleléséért felelős.
    HgaSignalQuality quality_;           // A jel minőségének értékelése.
#ifdef __DEBUG__
    HgaDiagnostics diagnostics_; // Hibakeresési információk gyűjtése.
#endif
#if HGA_AGC_ENABLED
    HgaAgc agc_; // Az automatikus erősítésvezérlés kezelése.
#endif
    HgaDecoder adaptiveEarly_{HgaDecoderKind::ADAPTIVE_EARLY}; // Az adaptív korai dekóder.
    HgaDecoder adaptiveNormal_{HgaDecoderKind::COMPENSATED};   // Az adaptív normál dekóder.
    HgaDecoder fixedEarly_{HgaDecoderKind::EARLY};             // A fix korai dekóder.
    uint32_t lowReference_ = 0;                                // Az alsó frekvencia referenciaértéke.
    uint32_t highReference_ = 0;                               // A felső frekvencia referenciaértéke.
    uint32_t lastFrameMs_ = 0;                                 // Az utolsó keret időbélyege milliszekundumban.
    uint16_t lowFrequency_ = HGA_LOW_FREQUENCY_DEFAULT;        // Az alsó frekvencia alapértelmezett értéke.
    uint8_t referenceTick_ = 0;                                // A referenciajel számlálója.
    uint8_t weakRun_ = 0;                                      // A gyenge jel futásának számlálója.
    bool haveFrame_ = false;                                   // Van érvényes keret?
    bool signalPresent_ = false;                               // Van jel?
    bool lastAdaptive_ = false;                                // Az utolsó adaptív dekóder eredménye.
    bool lastFixed_ = false;                                   // Az utolsó fix dekóder eredménye.
    int32_t lowEnergy_ = 0;                                    // Az alsó frekvencia energiája.
    int32_t highEnergy_ = 0;                                   // A felső frekvencia energiája.
    uint8_t carrierTick_ = 0;                                  // A vivőjel számlálója.
    bool carrierPresent_ = false;                              // Van vivőjel?
    bool agcEnabled_ = HGA_AGC_ENABLED;                        // Az automatikus erősítésvezérlés állapota.
#if HGA_TUNING_EEPROM_ENABLED
    bool calibrationLoaded_ = false; // Jelzi, hogy a kalibráció betöltődött-e.
#endif
};
