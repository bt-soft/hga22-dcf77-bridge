/**
 * @file HgaDecoder.h
 * @brief A soros EFR dekóderek és a táviratellenőrző kezelése.
 */
#pragma once

#include "HgaFrameParser.h"
#include "HgaSerialDecoder.h"

/**
 * @brief A párhuzamos dekóderek azonosítói.
 * @note Az ADAPTIVE_EARLY adaptív döntést és korai mintavételezést használ.
 */
enum class HgaDecoderKind : uint8_t { ADAPTIVE_EARLY = 1, COMPENSATED = 2, EARLY = 3 };

/**
 * @brief Egy bitdöntés feldolgozásának eredménye.
 * @note NONE: nincs jelentendő esemény, TIME: új időpont;
 * BROADCAST_ADDRESS: felismert broadcast cím,
 * BROADCAST: érvényes broadcast keret.
 */
enum class HgaDecodeResult : uint8_t {
    NONE, // Nincs jelentendő esemény.
    TIME, // Új időpont feldolgozva.
    BROADCAST_ADDRESS, // Felismert broadcast cím.
    BROADCAST, // Érvényes broadcast keret feldolgozása.
};

/**
 * @brief Egy soros dekóder és a hozzá tartozó táviratellenőrző.
 * @note A dekóder a bejövő biteket sorosan dolgozza fel, és a táviratellenőrző segítségével ellenőrzi a keretek épségét.
 */
class HgaDecoder {
  public:
    /**
     * @brief Konstruktor a dekóder inicializálásához.
     * @param kind A dekóder típusa; a korai változat korábbi mintavételezést használ.
     */
    explicit HgaDecoder(HgaDecoderKind kind) : serial_(kind == HgaDecoderKind::EARLY || kind == HgaDecoderKind::ADAPTIVE_EARLY), kind_(kind) {}

    /**
     * @brief Visszaadja a dekóder létrehozásakor megadott típusát.
     * @return A dekóder típusa.
     */
    HgaDecoderKind kind() const { return kind_; }

    /**
     * @brief A dekóder és a táviratellenőrző állapotának visszaállítása.
     */
    void reset() {
        serial_.reset();
        parser_.reset();
    }

    /**
     * @brief Egy bit feldolgozása a dekóderben.
     * @param bit A feldolgozandó bit.
     * @param[out] time A dekódolt idő; csak érvényes időtávirat esetén módosul.
     * @param now A feldolgozás monoton időpontja milliszekundumban.
     * @return A feldolgozás eredménye.
     */
    HgaDecodeResult push(bool bit, HgaTime::Time &time, uint32_t now);

    /**
     * @brief Jelzi, hogy a bájt- és keretvétel szünetel-e.
     * @param now Az aktuális rendszeridő milliszekundumban.
     * @return Igaz, ha sem bájt-, sem táviratvétel nincs folyamatban.
     */
    bool idle(uint32_t now) const { return !serial_.receiving() && parser_.idle(now); }

    /**
     * @brief Az utolsó feldolgozott érvényes broadcast keret adatmezője.
     * @return A broadcast keret adatmezőjének kezdőcíme.
     * @note Csak akkor érvényes, ha az utolsó feldolgozott keret érvényes broadcast keret volt.
     */
    const uint8_t *broadcastData() const { return parser_.broadcastData(); }
    /**
     * @brief Az aktuális broadcast keret adatmezőjének hossza.
     * @return A broadcast keret adatmezőjének hossza.
     * @note Címfelismeréskor és érvényes broadcast keret után használható.
     */
    uint8_t broadcastLength() const { return parser_.broadcastLength(); }
    /**
     * @brief Az aktuális broadcast keret vezérlőmezője.
     * @return A broadcast keret vezérlőmezője.
     * @note Címfelismeréskor és érvényes broadcast keret után használható.
     */
    uint8_t broadcastControl() const { return parser_.broadcastControl(); }

  private:
    /**
     * @brief A soros dekóder példánya.
     */
    HgaSerialDecoder serial_;

    /**
     * @brief A táviratellenőrző példánya.
     */
    HgaFrameParser parser_;

    /**
     * @brief A dekóder típusa a diagnosztikai számláláshoz.
     */
    const HgaDecoderKind kind_;
};
