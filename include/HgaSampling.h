/**
 * @file HgaSampling.h
 * @brief A Pico ADC-jének és a HGA-keverő PWM-jének kísérleti kezelése.
 */
#pragma once

#include <stdint.h>

#include "HgaSignalDecoder.h"

/**
 * @brief A VSYS-mérés állapota.
 */
enum class HgaSupplyResult : uint8_t {
    BUSY, // A mintasor vagy a dekóder miatt a mérés később ismétlendő.
    OK,   // Érvényes, nem telített ADC-eredmény készült.
    ERROR // Az ADC konverziója hibás vagy telített volt.
};

/**
 * @brief A legutóbbi vételszüneteltetési kísérlet sikertelenségének oka.
 */
enum class HgaPauseFailure : uint8_t {
    NONE,           // Nem történt kísérlet, vagy a szüneteltetés sikerült.
    DECODER_BUSY,   // A dekóder foglalt vagy a mintafeldolgozás folyamatban van.
    SAMPLES_QUEUED, // Minta vár feldolgozásra, vagy ADC-konverzió folyik.
    SAMPLE_ERROR    // Mintavesztés vagy hibás ADC-konverzió észlelhető.
};

/**
 * @brief Hardveresen 8 kHz-en mintavételez, és a mintákat dekódernek adja.
 *
 * A kizárólag a 0. magon használható osztály az ADC FIFO-megszakítását
 * lefoglalja. Az ADC csak az előzetesen ellenőrzött 3,3 V-os határok között
 * használható. A dekódolt időtáviratok nincsenek külön megerősítve.
 */
class HgaSampling {
  public:
    /**
     * @brief Elindítja a keverő PWM-jét és a folyamatos ADC-mintavételezést.
     * @return Igaz, ha a szükséges órajel- és PWM-beállítások elfogadhatók.
     */
    static bool begin();

    /**
     * @brief A HGA-keverő PWM-jét kapcsolja; kizárólag a 0. magon használható.
     * @param enabled Igaz esetén a keverőjel működik.
     */
    static void setMixerEnabled(bool enabled);

    /**
     * @brief Feldolgozza a várakozó mintákat és kezeli a mintavesztést.
     * @param decoder A 8 bites mintákat fogadó demodulátor.
     * @param[out] time A legutóbb dekódolt idő, csak siker esetén módosul.
     * @param pauseRequested Opcionális, atomi módon olvasott jelzés: igaz
     *        esetén egy minta feldolgozása után visszatér az átkapcsoláshoz.
     * @return Igaz, ha legalább egy ellenőrzött, de még nem megerősített
     *         időtáviratot dekódolt.
     */
    static bool service(HgaSignalDecoder &decoder, HgaTime::Time &time, const bool *pauseRequested = nullptr);

    /**
     * @brief A mintafeldolgozás kezdete óta észlelt túlcsordulásokat adja meg.
     * @return A felismert mintavesztési események száma.
     */
    static uint32_t overflowCount();

#ifdef __DEBUG__
    /**
     * @brief Kiolvassa és újraindítja a feldolgozott ADC-minták szélsőértékeit.
     * @param[out] minimum A legkisebb 8 bites minta.
     * @param[out] maximum A legnagyobb 8 bites minta.
     * @return Igaz, ha az előző lekérdezés óta érkezett minta.
     */
    static bool takeRange(uint8_t &minimum, uint8_t &maximum);

    /**
     * @brief Átveszi az előző lekérdezés óta megfigyelt legnagyobb sorfoglaltságot.
     * @return A körpufferben egyszerre várakozó minták maximális száma.
     */
    static uint16_t takeQueuePeak();

    /**
     * @brief Átveszi az észlelt mintavesztések okainak bitenkénti összesítését.
     * @return 1: ADC FIFO túlcsordulás, 2: szoftverpuffer megtelt,
     *         4: ADC-konverziós hiba; nulla, ha nem volt esemény.
     */
    static uint8_t takeOverflowReasons();
#endif

    /**
     * @brief Vételi szünetben és üres sor esetén szünetelteti a mintavételezést.
     *
     * A megkezdett ADC-konverziót lezárja, a megszakított dekóderállapotot
     * törli. Siker után a hívónak mindenképpen újra kell indítania a vételt.
     * Csak a 0. magon, futó mintavételezés esetén hívható.
     *
     * @param decoder A vételi szünetet és a feldolgozást kezelő demodulátor.
     * @param now A szünetvizsgálat monoton ideje milliszekundumban.
     * @param[out] failure Opcionális mutató a sikertelen kísérlet okához;
     *        siker esetén NONE, elhagyva nem történik hibakód-visszaadás.
     * @return Igaz, ha a mintavétel leállt; hamis esetén később ismétlendő.
     */
    static bool pauseForMaintenance(HgaSignalDecoder &decoder, uint32_t now, HgaPauseFailure *failure = nullptr);

    /**
     * @brief A DCF-kezdő perchatáron leállítja az ADC-t és a keverőjelet.
     *
     * A megkezdett konverziót lezárja, és a várakozó mintákat eldobja.
     * Mintavételi hiba esetén újraindítja a vételt és hibát jelez.
     * A 0. mag időzítő-megszakításából hívható; a feldolgozás és a friss,
     * megerősített idő ellenőrzése, majd a dekóder törlése a hívó feladata.
     * @param[out] failure A sikertelen átkapcsolás oka; siker esetén NONE.
     * @return Igaz, ha a mintavételezés és a keverő is leállt.
     */
    static bool pauseAtTransmissionBoundary(HgaPauseFailure &failure);

    /**
     * @brief Karbantartási szünet után újraindítja a HGA-mintavételezést.
     *
     * Kizárólag sikeres karbantartási vagy adási szünet után, a 0. magon
     * hívható.
     */
    static void resumeAfterMaintenance();

    /**
     * @brief Vételi szünetben röviden átkapcsolja az ADC-t a VSYS-osztóra.
     *
     * A mérés idejére szünetelteti a HGA-mintavételt, majd a részleges
     * jelfeldolgozást alaphelyzetbe állítja. A módszer csak a 0. magon
     * hívható, és az átkapcsolás körüli esetleges táviratvesztés hardveresen
     * még ellenőrizendő.
     *
     * @param decoder A vételi szünetet és a jelfeldolgozást kezelő demodulátor.
     * @param now A szünetvizsgálat monoton ideje milliszekundumban.
     * @param[out] millivolts A számított VSYS; csak siker esetén módosul.
     * @return A mérés eredménye vagy az újrapróbálás szükségessége.
     */
    static HgaSupplyResult measureVsys(HgaSignalDecoder &decoder, uint32_t now, uint32_t &millivolts);
};
