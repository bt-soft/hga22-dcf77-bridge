/**
 * @file HgaDiagnostics.cpp
 * @brief Időszakos HGA-diagnosztika és broadcast-puffer.
 */
#include "HgaDiagnostics.h"

#include <string.h>

#include "defines.h"

/**
 * @brief Gyűjti az energiamaximumokat és időszakosan a jelminőség szélsőértékeit.
 * @param low Az alsó hang relatív energiája.
 * @param high A felső hang relatív energiája.
 * @param ac A teljes mérési ablak váltakozó energiája.
 */
void HgaDiagnostics::energy(int32_t low, int32_t high, uint32_t ac) {
    if (low > data_.lowMax) {
        data_.lowMax = low;
    }
    if (high > data_.highMax) {
        data_.highMax = high;
    }
    if (ac > data_.acMax) {
        data_.acMax = ac;
    }
    if (++energyTick_ < 8) {
        return;
    }
    energyTick_ = 0;
    const int32_t peak = low > high ? low : high;
    if (peak < 200 || ac == 0) {
        return;
    }
    const uint64_t scaled = static_cast<uint64_t>(peak) * 5U / ac;
    const uint8_t quality = scaled > 100U ? 100U : static_cast<uint8_t>(scaled);
    if (quality < data_.qualityMin) {
        data_.qualityMin = quality;
    }
    if (quality > data_.qualityMax) {
        data_.qualityMax = quality;
    }
    data_.hasQuality = true;
}

/**
 * @brief Időszakosan rögzíti a referenciákat és a dekóderdöntések minőségét.
 * @param low Az alsó hang relatív energiája.
 * @param high A felső hang relatív energiája.
 * @param lowReference Az alsó hang lassan felejtő energiareferenciája.
 * @param highReference A felső hang lassan felejtő energiareferenciája.
 * @param adaptive Az adaptív bitdöntés.
 * @param fixed A rögzített küszöbű bitdöntés.
 */
void HgaDiagnostics::decision(int32_t low, int32_t high, uint32_t lowReference,
                              uint32_t highReference, bool adaptive, bool fixed) {
    if (++decisionTick_ < 81) {
        return;
    }
    decisionTick_ = 0;
    data_.lowReference = lowReference;
    data_.highReference = highReference;
    const int32_t peak = low > high ? low : high;
    if (peak < HGA_DECODER_ENERGY_THRESHOLD) {
        ++data_.weakWindows;
    } else if (adaptive != fixed) {
        ++data_.disagreements;
    }
    if (peak < 200) {
        return;
    }
    const uint32_t l = low > 0 ? static_cast<uint32_t>(low) : 0;
    const uint32_t h = high > 0 ? static_cast<uint32_t>(high) : 0;
    const uint8_t ratio = static_cast<uint8_t>(
        static_cast<uint64_t>(h) * 100U / (static_cast<uint64_t>(l) + h));
    if (ratio < data_.ratioMin) {
        data_.ratioMin = ratio;
    }
    if (ratio > data_.ratioMax) {
        data_.ratioMax = ratio;
    }
    data_.hasRatio = true;
}

/**
 * @brief Növeli a megadott dekóder érvényes időeredményeinek számlálóját.
 * @param kind Az eredményt szolgáltató párhuzamos dekóder azonosítója.
 */
void HgaDiagnostics::decoded(HgaDecoderKind kind) {
    const uint8_t index = static_cast<uint8_t>(kind);
    if (index >= 1 && index <= 3) {
        ++data_.decoded[index - 1U];
    }
}

/**
 * @brief A rövid időn belüli azonos jelzéseket kiszűrve megszámol egy körözvénycímet.
 * @param control A felismert keret vezérlőbájtja.
 * @param length A felismert keret adatmezőjének hossza bájtban.
 * @param now A felismerés monoton időpontja milliszekundumban.
 */
void HgaDiagnostics::broadcastAddress(uint8_t control, uint8_t length, uint32_t now) {
    if (haveAddress_ && now - lastAddressMs_ < 100U &&
        control == lastAddressControl_ && length == lastAddressLength_) {
        return;
    }
    haveAddress_ = true;
    lastAddressMs_ = now;
    lastAddressControl_ = control;
    lastAddressLength_ = length;
    ++data_.broadcastAddresses;
}

/**
 * @brief Egyedi, érvényes körözvényt tárol a nem blokkoló naplózáshoz.
 *
 * A túl hosszú vagy foglalt puffer miatt át nem vett üzeneteket külön számolja.
 * @param control A körözvény vezérlőbájtja.
 * @param data Az adatmező legalább length bájtot tartalmazó tömbje.
 * @param length Az adatmező hossza bájtban; legfeljebb 16 tárolható.
 * @param now A fogadás monoton időpontja milliszekundumban.
 */
void HgaDiagnostics::broadcast(uint8_t control, const uint8_t *data,
                               uint8_t length, uint32_t now) {
    if (length > sizeof(pending_.data)) {
        ++data_.broadcastDropped;
        return;
    }
    if (haveBroadcast_ && now - lastBroadcastMs_ < 100U &&
        control == lastBroadcast_.control && length == lastBroadcast_.length &&
        memcmp(data, lastBroadcast_.data, length) == 0) {
        return;
    }
    lastBroadcast_.control = control;
    lastBroadcast_.length = length;
    memcpy(lastBroadcast_.data, data, length);
    lastBroadcastMs_ = now;
    haveBroadcast_ = true;
    if (broadcastPending_) {
        ++data_.broadcastDropped;
        return;
    }
    pending_ = lastBroadcast_;
    broadcastPending_ = true;
}

/**
 * @brief Átadja és felszabadítja az egyetlen várakozó körözvénypuffert.
 * @param[out] message Az átvett üzenet; csak sikeres átvételkor módosul.
 * @return Igaz, ha volt átvehető körözvény.
 */
bool HgaDiagnostics::takeBroadcast(HgaBroadcast &message) {
    if (!broadcastPending_) {
        return false;
    }
    message = pending_;
    broadcastPending_ = false;
    return true;
}

/**
 * @brief Átadja és újraindítja az időszakos méréseket, megtartva az összesített számlálókat.
 * @return A lezárt időszak mérései és az indulás óta gyűjtött számlálók.
 */
HgaDiagnosticsData HgaDiagnostics::take() {
    const HgaDiagnosticsData result = data_;
    data_ = {};
    for (uint8_t i = 0; i < 3; ++i) {
        data_.decoded[i] = result.decoded[i];
    }
    data_.broadcastAddresses = result.broadcastAddresses;
    data_.broadcastDropped = result.broadcastDropped;
    return result;
}
