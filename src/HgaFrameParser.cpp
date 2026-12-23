/**
 * @file HgaFrameParser.cpp
 * @brief HGA CP56Time2a keretparszoló.
 */

#include "HgaFrameParser.h"

/**
 * @brief A bejövő bájt feldolgozása és a CP56Time2a keret összegyűjtése.
 *
 * @param b A következő dekódolt bájt.
 * @param[out] time Az érvényes időadat; csak siker esetén módosul.
 * @param now A bájt feldolgozásának monoton időpontja milliszekundumban.
 * @return Igaz, ha érvényes időtáviratból új időadatot adott vissza.
 */
bool HgaFrameParser::push(uint8_t b, HgaTime &time, uint32_t now) {

    broadcastReady_ = false;

    // Ha két másodpercig nem érkezett bájt, a részben összegyűjtött keretet eldobjuk.
    if ((used_ != 0 || discardRemaining_ != 0) && now - lastByteMs_ >= FRAME_TIMEOUT_MS) {
        reset();
    }

    // Frissítjük az utolsó bájt érkezésének idejét.
    lastByteMs_ = now;

    // Ha van hátralévő bájt, amit el kell dobni, azt most kezeljük.
    if (discardRemaining_ != 0) {
        --discardRemaining_;
        return false;
    }

    // Ha még nem gyűjtöttünk össze egyetlen bájtot sem, várjuk a keret kezdő bájtját.
    if (used_ == 0) {
        // Várjuk a keret kezdő bájtját (0x68).
        if (b == 0x68) {
            frame_[used_++] = b;
        }
        return false;
    }

    // Hozzáadjuk a bájtot a kerethez.
    frame_[used_++] = b;

    // A következő bájt hozzáadása a kerethez.
    if (used_ == 2 && (b < 3 || b > 19)) {
        used_ = 0;
        if (b == 0x68) {
            frame_[used_++] = b;
        }
        return false;
    }

    // Ellenőrizzük a keret hosszát és a formátumát a fejléc alapján.
    if ((used_ == 3 && b != frame_[1]) || (used_ == 4 && b != 0x68)) {
        used_ = 0;
        // Ha a fejléc nem megfelelő, visszaállítjuk a gyűjtést.
        if (b == 0x68) {
            frame_[used_++] = b;
        }
        return false;
    }

    // A nem idő- és nem broadcast kereteket a cím alapján átugorjuk.
    if (used_ == 7 && frame_[1] != 10 && (frame_[5] != 0xFF || frame_[6] != 0xFF)) {
        discardRemaining_ = frame_[1] - 3 + 2;
        used_ = 0;
        return false;
    }

    // Ellenőrizzük, hogy a keret elérte-e a minimális hosszát.
    if (used_ < 4 || used_ < frame_[1] + 6) {
        // A keret még nem érte el a teljes hosszát.
        return false;
    }

    uint8_t length = frame_[1]; // Az L érték: a vezérlő, az A1, az A2 és az adatbájtok együttes száma (a 4. bájttól).

    // Kiszámoljuk a 4. bájttól induló L bájt additív ellenőrzőösszegét.
    uint8_t checkCrcSum = 0;
    for (uint8_t i = 0; i < length; ++i) {
        checkCrcSum += frame_[4 + i];
    }

    // Ellenőrizzük a CRC-t és a keret formátumát.
    bool valid = frame_[4 + length] == checkCrcSum // A CRC egyezik?
                 && frame_[5 + length] == 0x16;    // A keret záró bájtja egyezik?

    // Broadcast keret érvényességének beállítása.
    broadcastReady_ = valid && frame_[5] == 0xFF && frame_[6] == 0xFF;

    valid = valid && length == 10 // Az L érték 10 (C + A1 + A2 + 7 bájt időadat)?
            && frame_[5] == 0x00  // A keret 5. bájtja (A1) 0?
            && frame_[6] == 0x00; // A keret 6. bájtja (A2) 0?

    // Ha a keret érvényes, megpróbáljuk megszerezni az időadatokat.
    if (valid) {
        HgaTime t;

        // Kiolvassuk az időadatokat a keretből.
        // frame_[7] = az ezredmásodperc alsó 8 bitje
        // frame_[8] & 3 = az ezredmásodperc felső 2 bitje
        t.millisecond = frame_[7] | ((frame_[8] & 3) << 8); // Az ezredmásodperc értéke (0-999)

        // Másodperc és a perc
        t.second = frame_[8] >> 2; // A másodperc értéke (0-59)

        // Perc és az óra
        t.minute = frame_[9] & 0x3f; // A perc értéke (0-59)

        // Óra és a nyári idő
        t.hour = frame_[10] & 0x1f;              // Az óra értéke (0-23)
        t.summerTime = (frame_[10] & 0x80) != 0; // Nyári idő jelző

        // A hónap napja és a hét napja
        t.day = frame_[11] & 0x1f;            // A hónap napja (1-31)
        t.weekday = (frame_[11] >> 5) & 0x07; // A hét napja (1 = hétfő, 7 = vasárnap)

        // Hónap
        t.month = frame_[12] & 0x0f; // A hónap értéke (1-12)

        // Év
        t.year = 2000 + (frame_[13] & 0x7f); // Az év értéke (2000-2099)

        // Ellenőrizzük az időadatok érvényességét: akkor valid az idő, ha minden mező érvényes.
        valid = !(frame_[9] & 0x80)                                       // Az érvényesség jelző bitje ne legyen beállítva
                && t.millisecond < 1000                                   // Az ezredmásodperc értéke 0-999 között legyen
                && t.second < 60                                          // A másodperc értéke 0-59 között legyen
                && t.minute < 60                                          // A perc értéke 0-59 között legyen
                && t.hour < 24                                            // Az óra értéke 0-23 között legyen
                && t.month >= 1 && t.month <= 12                          // A hónap értéke 1-12 között legyen
                && t.day >= 1 && t.day <= hgaDaysInMonth(t.year, t.month) // A nap értéke 1 és az adott hónap napjainak száma között legyen
                && frame_[13] <= 99;                                      // Az év utolsó két számjegye 0-99 között legyen

        // Ha az időadatok érvényesek, frissítjük a time változót.
        if (valid) {
            time = t;
        }
    }

    // Jelezzük, hogy a keret feldolgozása befejeződött.
    used_ = 0;

    return valid;
}
