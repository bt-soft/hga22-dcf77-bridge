/**
 * @file HgaTimeConfirmation.h
 * @brief Külön HGA-időtáviratok összehasonlítása monoton idő alapján.
 */
#pragma once

#include <stdint.h>

#include "HgaTime.h"

/**
 * @brief Egy új időeredmény feldolgozásának eredménye.
 */
enum class HgaConfirmationResult : uint8_t {
    INVALID,     // Hibás dátum, idő vagy monoton idő.
    DUPLICATE,   // A korábbi távirat ismételt dekódereredménye.
    PENDING,     // Még csak egy külön távirat áll rendelkezésre.
    CONFIRMED,   // Két külön, időben összhangban lévő távirat érkezett.
    INCONSISTENT // Az eltelt idő és a táviratok ideje nem egyezik.
};

/**
 * @brief Két független HGA-időtávirattal ellenőrzi a vett idő következetességét.
 *
 * A vett helyi időt és hétköznapot használja, és az eltelt monoton idővel
 * továbbfuttatja. Az óraátállást a vett táviratok jelzik; vételkiesés
 * alatt a program nem tudja megállapítani, hogy történt-e átállás.
 * A siker önmagában nem igazolja az adás további feltételeit és pontosságát.
 */
class HgaTimeConfirmation {
  public:
    /**
     * @brief Feldolgoz egy ellenőrzött, de még meg nem erősített időeredményt.
     *
     * A nyáriidő-jelző két távirat között észlelt változásakor az egyórás
     * ugrást figyelembe veszi, de az átállás időpontját nem számítja ki.
     * @param time A távirat helyi dátuma, ideje és nyáriidő-jelzője.
     * @param nowMs A távirat vételéhez tartozó monoton idő milliszekundumban.
     * @return Az eredmény; hiba vagy ellentmondás esetén a megerősítés megszűnik.
     */
    HgaConfirmationResult accept(const HgaTime &time, uint64_t nowMs);

    /**
     * @brief Jelzi, hogy a két távirattal igazolt idő még nem járt-e le.
     * @param nowMs Az aktuális monoton idő milliszekundumban.
     * @return Igaz, ha legfeljebb egy óra telt el az utolsó megerősítés óta.
     */
    bool valid(uint64_t nowMs) const;

    /**
     * @brief Jelzi, hogy a megerősített időhöz 30 másodpercen belüli távirat tartozik-e.
     * @param nowMs Az aktuális monoton idő milliszekundumban.
     * @return Igaz, ha az idő megerősített és az utolsó távirat friss.
     */
    bool recentlyConfirmed(uint64_t nowMs) const;

    /**
     * @brief A megerősített távirattól eltelt monoton idővel továbbfuttatja az órát.
     *
     * A legutóbb vett helyi időt és nyáriidő-jelzőt használja. Vételkiesés
     * alatti óraátállást és szökőmásodpercet nem ismer fel; a pontosság
     * hardveren nem igazolt.
     * @param nowMs Az aktuális monoton idő milliszekundumban.
     * @param[out] time A helyi dátum és idő; hiba esetén nem módosul.
     * @return Igaz, ha a megerősítés még érvényes és a dátum továbbfuttatható.
     */
    bool clock(uint64_t nowMs, HgaTime &time) const;

    /**
     * @brief Kijelzéshez továbbfuttatja az utolsó ellenőrzött időjelöltet.
     *
     * A jelölt egyetlen táviratból vagy ellentmondás után is származhat:
     * nem számít megerősített időnek és adás engedélyezésére nem használható.
     * Legfeljebb az egyórás továbbfutási határig érhető el.
     *
     * @param nowMs Az aktuális monoton idő milliszekundumban.
     * @param[out] time A helyi dátum és idő; hiba esetén nem módosul.
     * @return Igaz, ha létezik továbbfuttatható, még nem lejárt időjelölt.
     */
    bool candidateClock(uint64_t nowMs, HgaTime &time) const;

    /**
     * @brief Mintavesztés után megszünteti a megerősítést és a függő összevetést.
     *
     * Az utolsó idő kizárólag nem megerősített kijelzési jelöltként,
     * az eredeti lejárati időig marad meg. Az új megerősítéshez ismét
     * két külön távirat szükséges.
     */
    void invalidateSynchronization();

    /**
     * @brief Érvényteleníti a korábbi táviratot és az idő megerősítését.
     */
    void reset();

  private:
    HgaTime lastTime_ = {};             // Az utolsó ellenőrzött idő.
    uint64_t lastReceivedMs_ = 0;       // Az utolsó távirat vétele óta eltelt monoton idő milliszekundumban.
    bool haveCandidate_ = false;        // Van függőben lévő időjelölt?
    bool haveDisplayCandidate_ = false; // Van kijelzési jelölt?
    bool confirmed_ = false;            // Az idő megerősített?
};
