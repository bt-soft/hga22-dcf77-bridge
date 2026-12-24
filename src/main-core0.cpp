/**
 * @file main.cpp
 * @brief Kétmagos, kísérleti HGA-vevő és állapotkijelzés.
 *
 * A DCF77-adás kísérleti, induláskor kikapcsolt és megerősített időt igényel.
 */
#include <Arduino.h>
#include <inttypes.h>
#include <pico/time.h>
#include <stdio.h>
#include <string.h>

#include "HgaTime.h"
#include "defines.h"
#if HGA_TUNING_EEPROM_ENABLED
#include "HgaCalibration.h"
#endif

#include "Dcf77Transmitter.h"
#include "HgaSampling.h"
#include "HgaSignalDecoder.h"
#include "HgaTimeConfirmation.h"
#include "MenuSettings.h"
#include "inter-core-memory.h"

// Core-0 állapot és konfiguráció.
// Azért tesszük külön namespace-be, hogy a core-0 állapot és konfigurációja elkülönüljön a core-1-től.

namespace {
constexpr uint8_t DCF_INTERVAL_MIN_MINUTES = MenuSettingsValues::INTERVAL_MIN;
constexpr uint8_t DCF_INTERVAL_SHORT_MINUTES = MenuSettingsValues::INTERVAL_SHORT;
constexpr uint8_t DCF_INTERVAL_DEFAULT_MINUTES = MenuSettingsValues::INTERVAL_DEFAULT;
constexpr uint8_t DCF_INTERVAL_LONG_MINUTES = MenuSettingsValues::INTERVAL_LONG;
constexpr uint8_t DCF_INTERVAL_MAX_MINUTES = MenuSettingsValues::INTERVAL_MAX;
constexpr uint32_t MILLISECONDS_PER_SECOND = 1000U;      // Egy másodperc ezredmásodpercben.
constexpr uint32_t MICROSECONDS_PER_MILLISECOND = 1000U; // Egy ezredmásodperc mikroszekundumban.
constexpr uint32_t MILLISECONDS_PER_MINUTE = Dcf77Schedule::SECONDS_PER_MINUTE * MILLISECONDS_PER_SECOND;
constexpr uint32_t DCF_RETRY_INTERVAL_MS = 200U; // Ennyit vár két adásindítási kísérlet között.
constexpr uint32_t SETTINGS_SETTLE_MS = 2000U;   // A gyors menümódosításokat ennyi ideig gyűjti.
constexpr uint32_t SETTINGS_RETRY_MS = 60000U;   // Sikertelen beállításmentés újrapróbálása.

HgaSignalDecoder receiver;        // HGA vevő és adó állapotai
HgaTimeConfirmation confirmation; // HGA vevő és adó példányok inicializálása.
Dcf77Transmitter transmitter;     // DCF77 adó és időzítő példányok inicializálása.
Dcf77Interval dcfWait;            // DCF77 adási időköz kezelése.

bool samplingReady = false;
bool transmitterReady = false;
volatile bool dcfEnabled = false;
volatile bool dcfPaused = false;
bool dcfFault = false;
bool dcfInvalidTime = false;
bool dcfLeapGuard = false;
volatile HgaPauseFailure dcfPauseFailure = HgaPauseFailure::NONE;
volatile uint8_t dcfInterval = DCF_INTERVAL_DEFAULT_MINUTES;

// Menü beállítások és állapotok.
MenuSettingsValues menuSettings = {HGA_AGC_ENABLED != 0, false, DCF_INTERVAL_DEFAULT_MINUTES};
MenuSettingsValues savedMenuSettings = menuSettings;
bool menuSavePending = false;
bool menuSaveAttempted = false;
bool menuSettingsError = false;
uint32_t menuChangedMs = 0;
uint32_t menuLastAttemptMs = 0;
uint32_t lastDcfAttemptMs = 0;
volatile bool tuningClearPending = false;

// DCF77 adás állapotai és vezérlőflagek.
bool dcfReceiverReset = false;
bool dcfProcessing = false;
bool dcfStartPending = false;
volatile uint32_t dcfRejected = 0;

#ifdef __DEBUG__
constexpr size_t LOG_CAPACITY = 640;
char pendingLog[LOG_CAPACITY];
size_t pendingLength = 0;
size_t pendingPosition = 0;
uint32_t droppedLogs = 0;
const char *menuSettingsStatus = "NINCS";
#endif

HgaConfirmationResult lastConfirmation = HgaConfirmationResult::PENDING;

#if HGA_TUNING_EEPROM_ENABLED
uint16_t savedFrequency = 0;
uint16_t pendingFrequency = 0;
bool savePending = false;
bool saveAttempted = false;
bool calibrationError = false;
uint32_t lastSaveAttempt = 0;

#ifdef __DEBUG__
const char *calibrationStatus = "NINCS";
#endif

#endif // HGA_TUNING_EEPROM_ENABLED

/**
 * @brief A perchatáron ellenőrzi a feltételeket, és átkapcsolja a vételt adásra.
 *
 * A 0. mag időzítő-megszakításában fut. Feldolgozás közben vagy érvénytelen
 * időnél elutasítja az aktuális kísérletet. A sikeres átkapcsolás után az
 * adás végéig szünetelteti a vételt.
 * @param finalAttempt Igaz az adott perchatár utolsó indítási kísérleténél.
 * @return Igaz, ha a DCF-vivő indításának szoftveres feltételei teljesülnek.
 */
bool startDcfAtBoundary(bool finalAttempt) {
    if (__atomic_load_n(&dcfProcessing, __ATOMIC_ACQUIRE)) {
        dcfPauseFailure = HgaPauseFailure::DECODER_BUSY;
        __atomic_store_n(&dcfStartPending, !finalAttempt, __ATOMIC_RELEASE);
        if (finalAttempt) {
            ++dcfRejected;
        }
        return false;
    }
    __atomic_store_n(&dcfStartPending, false, __ATOMIC_RELEASE);
    if (!dcfEnabled || tuningClearPending || !confirmation.recentlyConfirmed(time_us_64() / MICROSECONDS_PER_MILLISECOND)) {
        dcfPauseFailure = HgaPauseFailure::NONE;
        if (finalAttempt) {
            ++dcfRejected;
        }
        return false;
    }
    HgaPauseFailure failure;
    if (!HgaSampling::pauseAtTransmissionBoundary(failure)) {
        dcfPauseFailure = failure;
        if (finalAttempt) {
            ++dcfRejected;
        }
        return false;
    }
    dcfPauseFailure = HgaPauseFailure::NONE;
    dcfPaused = true;
    return true;
}

#ifdef __DEBUG__
/**
 * @brief A legutóbbi HGA-átkapcsolási akadály naplóban használható neve.
 * @param failure Az átkapcsoláskor észlelt akadály vagy NONE.
 * @return Ékezet nélküli, statikus állapotnév.
 */
const char *dcfPauseFailureName(HgaPauseFailure failure) {
    switch (failure) {
        case HgaPauseFailure::NONE:
            return "NINCS";
        case HgaPauseFailure::DECODER_BUSY:
            return "KERET";
        case HgaPauseFailure::SAMPLES_QUEUED:
            return "MINTASOR";
        case HgaPauseFailure::SAMPLE_ERROR:
            return "MINTAHIBA";
    }
    return "ALLAPOT_HIBA";
}
#endif

/**
 * @brief Egy ellenőrzött HGA-időt fogad, és kezeli a hangolás mentési igényét.
 * @param time A dekóder által visszaadott, még külön nem megerősített időtávirat.
 */
void acceptReceivedTime(const HgaTime::Time &time) {
    if (transmitter.active() && !dcfPaused) {
        transmitter.stop();
    }
    lastConfirmation = confirmation.accept(time, time_us_64() / MICROSECONDS_PER_MILLISECOND);
#if HGA_TUNING_EEPROM_ENABLED
    if (lastConfirmation == HgaConfirmationResult::INVALID || lastConfirmation == HgaConfirmationResult::INCONSISTENT) {
        savePending = false;
    } else if (lastConfirmation == HgaConfirmationResult::CONFIRMED && receiver.calibrationReady()) {
        const uint16_t frequency = receiver.lowFrequency();
        if (frequency == savedFrequency) {
            savePending = false;
        } else if (!savePending || frequency != pendingFrequency) {
            pendingFrequency = frequency;
            savePending = true;
            saveAttempted = false;
        }
    }
#endif
}

/**
 * @brief A módosított menüértékekhez ütemezi vagy visszavonja a flash-mentést.
 *
 * A rövid időn belüli változásokat egyetlen írásba vonja össze. Sérült vagy
 * sikertelenül mentett rekord esetén az egyező értékeket is újra kell menteni.
 */
void noteMenuSettingsChanged() {
    menuSavePending = menuSettingsError || menuSettings.agcEnabled != savedMenuSettings.agcEnabled || menuSettings.dcfEnabled != savedMenuSettings.dcfEnabled || menuSettings.dcfInterval != savedMenuSettings.dcfInterval;
    menuSaveAttempted = false;
    menuChangedMs = millis();
}

/**
 * @brief Biztonságos vételi szünetben megpróbálja elmenteni a menübeállításokat.
 *
 * Sikertelen írásnál hibát jelez, és a következő próbával vár. Ütemezett
 * vagy folyó DCF-adás közben nem ír flash-t.
 * @param now Az aktuális monoton idő milliszekundumban.
 * @return Igaz, ha ebben a hívásban flash-mentést kísérelt meg.
 */
bool saveMenuSettingsWhenSafe(uint32_t now) {
    if (!menuSavePending || transmitter.active() || dcfPaused || tuningClearPending || now - menuChangedMs < SETTINGS_SETTLE_MS || (menuSaveAttempted && now - menuLastAttemptMs < SETTINGS_RETRY_MS)) {
        return false;
    }
    if (samplingReady && !HgaSampling::pauseForMaintenance(receiver, now)) {
        return false;
    }
    const bool saved = MenuSettings::save(menuSettings);
    if (samplingReady) {
        HgaSampling::resumeAfterMaintenance();
    }
    menuSaveAttempted = true;
    menuLastAttemptMs = millis();
    if (saved) {
        savedMenuSettings = menuSettings;
        menuSavePending = false;
        menuSettingsError = false;
#ifdef __DEBUG__
        menuSettingsStatus = "MENTVE";
#endif
    } else {
        menuSettingsError = true;
#ifdef __DEBUG__
        menuSettingsStatus = "MENTESI_HIBA";
#endif
    }
    return true;
}

#ifdef __DEBUG__
/**
 * @brief A rendelkezésre álló hely mértékéig várakozás nélkül üríti a naplót.
 */
void flushLog() {
    if (pendingPosition >= pendingLength) {
        return;
    }
    const int available = Serial.availableForWrite();
    if (available <= 0) {
        return;
    }
    size_t count = pendingLength - pendingPosition;
    if (count > static_cast<size_t>(available)) {
        count = static_cast<size_t>(available);
    }
    pendingPosition += Serial.write(reinterpret_cast<const uint8_t *>(pendingLog + pendingPosition), count);
}

/**
 * @brief A várakozó broadcast-keretet hexadecimálisan a szabad naplópufferbe
 * teszi.
 */
void queueBroadcast() {
    if (pendingPosition != pendingLength) {
        return;
    }
    HgaBroadcast message;
    if (!receiver.diagnostics().takeBroadcast(message)) {
        return;
    }
    int length = snprintf(pendingLog, sizeof(pendingLog), "Broadcast C=%02X adat=", static_cast<unsigned>(message.control));
    if (length < 0 || static_cast<size_t>(length) >= sizeof(pendingLog)) {
        ++droppedLogs;
        return;
    }
    size_t position = static_cast<size_t>(length);
    for (uint8_t i = 0; i < message.length; ++i) {
        length = snprintf(pendingLog + position, sizeof(pendingLog) - position, "%02X", static_cast<unsigned>(message.data[i]));
        if (length < 0 || static_cast<size_t>(length) >= sizeof(pendingLog) - position) {
            ++droppedLogs;
            return;
        }
        position += static_cast<size_t>(length);
    }
    const char textLabel[] = " szoveg=";
    if (position + sizeof(textLabel) - 1U + message.length + 1U > sizeof(pendingLog)) {
        ++droppedLogs;
        return;
    }
    memcpy(pendingLog + position, textLabel, sizeof(textLabel) - 1U);
    position += sizeof(textLabel) - 1U;
    for (uint8_t i = 0; i < message.length; ++i) {
        const uint8_t byte = message.data[i];
        pendingLog[position++] = byte >= 0x20U && byte <= 0x7EU ? static_cast<char>(byte) : '.';
    }
    pendingLog[position++] = '\n';
    pendingLength = position;
    pendingPosition = 0;
}
#endif

/**
 * @brief A kijelzőről átvett menüparancsot a vevőmag állapotán végrehajtja.
 * @param command A végrehajtandó, esetleg üres parancs.
 */
void processMenuCommand(MenuCommand command) {
    if (command == MenuCommand::AGC) {
        receiver.setAgcEnabled(!receiver.agcEnabled());
        menuSettings.agcEnabled = receiver.agcEnabled();
        noteMenuSettingsChanged();
    } else if (command == MenuCommand::DCF) {
        if (dcfEnabled) {
            dcfEnabled = false;
            dcfInvalidTime = false;
            if (transmitter.active()) {
                transmitter.stop();
            }
            menuSettings.dcfEnabled = false;
            noteMenuSettingsChanged();
        } else if (transmitterReady && !dcfFault) {
            dcfEnabled = true;
            dcfWait.update(dcfInterval, millis());
            menuSettings.dcfEnabled = true;
            noteMenuSettingsChanged();
        }
    } else if (command == MenuCommand::INTERVAL) {
        if (transmitter.active() && !dcfPaused) {
            transmitter.stop();
        }
        dcfInterval = dcfInterval == DCF_INTERVAL_MIN_MINUTES       ? DCF_INTERVAL_SHORT_MINUTES
                      : dcfInterval == DCF_INTERVAL_SHORT_MINUTES   ? DCF_INTERVAL_DEFAULT_MINUTES
                      : dcfInterval == DCF_INTERVAL_DEFAULT_MINUTES ? DCF_INTERVAL_LONG_MINUTES
                      : dcfInterval == DCF_INTERVAL_LONG_MINUTES    ? DCF_INTERVAL_MAX_MINUTES
                                                                    : DCF_INTERVAL_MIN_MINUTES;
        dcfWait.update(dcfInterval, millis());
        menuSettings.dcfInterval = dcfInterval;
        noteMenuSettingsChanged();
    } else if (command == MenuCommand::CLEAR_TUNING) {
#if HGA_TUNING_EEPROM_ENABLED && HGA_AUTO_TUNE_ENABLED
        if (transmitter.active() && !dcfPaused) {
            transmitter.stop();
        }
        tuningClearPending = true;
#endif
    }
}

/**
 * @brief Teljesült indítási feltételeknél előkészíti a következő DCF-adást.
 * @param now A főciklus aktuális monoton időpontja milliszekundumban.
 */
void prepareDcfIfReady(uint32_t now) {

    // Ellenőrzi, hogy a DCF-adás előkészíthető-e.
    if (dcfEnabled && !transmitter.active() && !dcfPaused && !tuningClearPending && (!menuSavePending || menuSaveAttempted) && static_cast<int32_t>(now - dcfWait.nextStartMs()) >= 0 &&
        now - lastDcfAttemptMs >= DCF_RETRY_INTERVAL_MS && confirmation.recentlyConfirmed(time_us_64() / MICROSECONDS_PER_MILLISECOND)) {
        lastDcfAttemptMs = now;
        dcfInvalidTime = false;
        dcfLeapGuard = false;
        const uint64_t nowUs = time_us_64();
        HgaTime::Time start;

        // Lekéri az aktuális időt a megerősítő modulból.
        if (confirmation.clock(nowUs / MICROSECONDS_PER_MILLISECOND, start)) {
            uint32_t waitMs = MILLISECONDS_PER_MINUTE - static_cast<uint32_t>(start.second) * MILLISECONDS_PER_SECOND - start.millisecond;
            const uint8_t seconds = Dcf77Schedule::SECONDS_PER_MINUTE - start.second;
            start.millisecond = 0;
            for (uint8_t i = 0; i < seconds; ++i) {
                HgaTime::advanceEuropeanSecond(start);
            }
            if (waitMs < MILLISECONDS_PER_SECOND) {
                waitMs += MILLISECONDS_PER_MINUTE;
                for (uint8_t i = 0; i < Dcf77Schedule::SECONDS_PER_MINUTE; ++i) {
                    HgaTime::advanceEuropeanSecond(start);
                }
            }
            if (!Dcf77Schedule::leapWindowClear(start)) {
                dcfLeapGuard = true;
                return;
            }

            // Előkészíti a DCF-keret adatstruktúráját.
            uint8_t frames[Dcf77Schedule::MINUTES][Dcf77Schedule::FRAME_BITS];

            // Összeállítja a DCF-keret bitjeit a kezdő időpont alapján.
            dcfInvalidTime = !Dcf77Schedule::prepare(start, frames);

            // Megkísérli elindítani a DCF-adást a számított várakozási idő után.
            if (!dcfInvalidTime && !transmitter.start(nowUs + static_cast<uint64_t>(waitMs) * MICROSECONDS_PER_MILLISECOND, frames, startDcfAtBoundary)) {
                dcfFault = true;
                dcfEnabled = false;
            }
        }
    }
}

/**
 * @brief Időszakosan közzéteszi a vevő állapotát és elkészíti a naplósort.
 * @param now A főciklus aktuális monoton időpontja milliszekundumban.
 * @param overflows A felismert mintavesztési események száma.
 * @param supplyAttempted Igaz, ha már történt tápfeszültség-mérési kísérlet.
 * @param supplyValid Igaz, ha a legutóbbi tápfeszültség-mérés érvényes.
 * @param supplyMv A legutóbbi érvényes tápfeszültség millivoltban.
 */
void publishReceiverState(uint32_t now, uint32_t overflows, bool supplyAttempted, bool supplyValid, uint32_t supplyMv) {
    static uint32_t lastReport = 0;
    if (now - lastReport >= 1000U) {
        lastReport = now;
        DisplayState state = {};
        state.samplingInitialized = true;
        state.samplingReady = true;
        state.settingsError = menuSettingsError;
        state.settingsPending = menuSavePending;
#if HGA_TUNING_EEPROM_ENABLED
        state.calibrationError = calibrationError;
#endif
        state.supplyAttempted = supplyAttempted;
        state.supplyValid = supplyValid;
        state.supplyMv = supplyMv;
        const uint64_t clockNow = time_us_64() / 1000U;
        state.timeConfirmed = confirmation.clock(clockNow, state.time);
        state.timeValid = state.timeConfirmed || confirmation.candidateClock(clockNow, state.time);
        receiver.status(state.carrier, state.gain);
        state.dcfFreshTime = state.timeConfirmed && confirmation.recentlyConfirmed(clockNow);
        state.synchronized = state.dcfFreshTime && state.carrier;
        state.snrValid = state.carrier && receiver.snr(state.snrDb);
        state.frequency = receiver.lowFrequency();
        state.overflows = overflows;
        state.agcEnabled = receiver.agcEnabled();
        state.dcfEnabled = dcfEnabled;
        state.dcfError = dcfFault;
        state.dcfInterval = dcfInterval;
        state.dcfProgress = transmitter.progress();
        state.tuningClearPending = tuningClearPending;
        if (!state.dcfFreshTime) {
            dcfPauseFailure = HgaPauseFailure::NONE;
        }
        const Dcf77StatusInput dcfInput = {dcfEnabled, dcfFault || dcfInvalidTime, transmitter.active(), state.dcfProgress, now, dcfWait.nextStartMs(), dcfLeapGuard && state.dcfFreshTime};
        state.dcfStatus = dcf77Status(dcfInput);
        publishDisplayState(state);
#ifdef __DEBUG__
        uint8_t minimum = 0;
        uint8_t maximum = 0;
        const bool range = HgaSampling::takeRange(minimum, maximum);
        const HgaDiagnosticsData diagnostics = receiver.diagnostics().take();
        const uint16_t queuePeak = HgaSampling::takeQueuePeak();
        const uint8_t overflowReasons = HgaSampling::takeOverflowReasons();
        if (pendingPosition == pendingLength) {
            char supplyText[20];
            if (supplyValid) {
                snprintf(supplyText, sizeof(supplyText), "%lu.%03luV", static_cast<unsigned long>(supplyMv / 1000U), static_cast<unsigned long>(supplyMv % 1000U));
            } else {
                snprintf(supplyText, sizeof(supplyText), "%s", supplyAttempted ? "HIBA" : "--");
            }
            char snrText[12];
            if (state.snrValid) {
                snprintf(snrText, sizeof(snrText), "%+ddB", static_cast<int>(state.snrDb));
            } else {
                snprintf(snrText, sizeof(snrText), "--");
            }
            const int length = snprintf(pendingLog, sizeof(pendingLog),
                                        "AGC=%s%u ADC=%s%u-%u VSYS=%s SNR=%s FSK=%" PRId32 "/%" PRId32 " AC=%" PRIu32 " R=%u-%u "
                                        "Q=%u-%u D=%u W=%u F=%u/%c Viv=%s Szink=%s OVF=%" PRIu32 "/%u QP=%u "
                                        "REF=%" PRIu32 "/%" PRIu32 " DEC=A:%" PRIu32 " C:%" PRIu32 " E:%" PRIu32 " BC=%" PRIu32 "/%" PRIu32 " Kal=%s Ido=%s "
                                        "DCF=%s/%u/%u DcfHatra=%" PRIu32 "s DcfFriss=%u DcfHga=%s DcfElutasit=%" PRIu32 " Beall=%s Eredmeny=%u Kimaradt=%" PRIu32 "\n",
                                        state.agcEnabled ? "" : "OFF/", static_cast<unsigned>(state.gain), range ? "" : "?", static_cast<unsigned>(minimum), static_cast<unsigned>(maximum), supplyText, snrText,
                                        diagnostics.lowMax, diagnostics.highMax, diagnostics.acMax, static_cast<unsigned>(diagnostics.hasRatio ? diagnostics.ratioMin : 0), static_cast<unsigned>(diagnostics.ratioMax),
                                        static_cast<unsigned>(diagnostics.hasQuality ? diagnostics.qualityMin : 0), static_cast<unsigned>(diagnostics.qualityMax), static_cast<unsigned>(diagnostics.disagreements),
                                        static_cast<unsigned>(diagnostics.weakWindows), static_cast<unsigned>(state.frequency), receiver.tuningStatus(now), state.carrier ? "OK" : "--", state.synchronized ? "OK" : "--",
                                        overflows, static_cast<unsigned>(overflowReasons), static_cast<unsigned>(queuePeak), diagnostics.lowReference, diagnostics.highReference, diagnostics.decoded[0],
                                        diagnostics.decoded[1], diagnostics.decoded[2], diagnostics.broadcastAddresses, diagnostics.broadcastDropped,
#if HGA_TUNING_EEPROM_ENABLED
                                        savePending && !saveAttempted ? "FUGGO" : calibrationStatus,
#else
                                        "LETILTVA",
#endif
                                        state.timeConfirmed ? "OK"
                                        : state.timeValid   ? "JEL"
                                                            : "--",
                                        dcf77StateName(state.dcfStatus.state), static_cast<unsigned>(state.dcfProgress), static_cast<unsigned>(state.dcfInterval), state.dcfStatus.remainingSeconds,
                                        static_cast<unsigned>(state.dcfFreshTime), dcfPauseFailureName(dcfPauseFailure), dcfRejected, menuSavePending && !menuSaveAttempted ? "FUGGO" : menuSettingsStatus,
                                        static_cast<unsigned>(lastConfirmation), droppedLogs);
            if (length > 0 && static_cast<size_t>(length) < sizeof(pendingLog)) {
                pendingLength = static_cast<size_t>(length);
                pendingPosition = 0;
            } else {
                ++droppedLogs;
            }
        } else {
            ++droppedLogs;
        }
#endif
    }
}

/**
 * @brief Zárolva átveszi, majd feldolgozza a kijelző függő menüparancsát.
 */
void processPendingMenuCommand() { processMenuCommand(takeMenuCommand()); }

/**
 * @brief Kezeli a HGA-vétel szüneteltetését és a DCF-adás utáni újraindítását.
 *
 * A megszakítás által beállított adási állapotot minden feltételnél újra
 * megvizsgálja, majd az adás végeztével törli a korábbi időmegerősítést.
 */
void handleDcfReceptionTransitions() {
    if (dcfPaused && !dcfReceiverReset) {
        receiver.reset();
        dcfReceiverReset = true;
    }
    if (dcfPaused && !transmitter.active()) {
        dcfWait.finish(millis(), dcfInterval);
        receiver.restartAgc();
        HgaSampling::setMixerEnabled(true);
        HgaSampling::resumeAfterMaintenance();
        confirmation.invalidateSynchronization();
        lastConfirmation = HgaConfirmationResult::PENDING;
        dcfPaused = false;
        dcfReceiverReset = false;
        if (transmitter.error()) {
            dcfFault = true;
            dcfEnabled = false;
        }
    }
}

/**
 * @brief Feldolgozza a HGA-mintákat és kezeli a mintavesztést vagy az idő lejáratát.
 *
 * Mintavesztéskor az időmegerősítést törli; az előkészített adást akkor is
 * leállítja, ha a megerősített idő közben már nem friss.
 * @return Az észlelt mintavesztési események aktuális száma.
 */
uint32_t serviceReceiverSamples() {
    HgaTime::Time time;
    if (!dcfPaused && HgaSampling::service(receiver, time, &dcfStartPending)) {
        acceptReceivedTime(time);
    }
    static uint32_t reportedOverflows = 0;
    const uint32_t overflows = HgaSampling::overflowCount();
    if (overflows != reportedOverflows) {
        if (transmitter.active() && !dcfPaused) {
            transmitter.stop();
        }
        confirmation.invalidateSynchronization();
        lastConfirmation = HgaConfirmationResult::PENDING;
#if HGA_TUNING_EEPROM_ENABLED
        savePending = false;
#endif
        reportedOverflows = overflows;
    }
    if (transmitter.active() && !dcfPaused && !confirmation.recentlyConfirmed(time_us_64() / MICROSECONDS_PER_MILLISECOND)) {
        transmitter.stop();
    }
    return overflows;
}

/**
 * @brief Átadja a feldolgozási pontot a DCF-indításnak, majd kezeli az adóhibát.
 *
 * A jelzés feloldása után az ADC tovább mintavételez, de függő átkapcsolásnál
 * megvárja az időzítő következő próbáját, mielőtt a feldolgozás folytatódna.
 */
void waitForDcfStart() {
    __atomic_store_n(&dcfProcessing, false, __ATOMIC_RELEASE);
    while (__atomic_load_n(&dcfStartPending, __ATOMIC_ACQUIRE) && transmitter.active() && !dcfPaused) {
        tight_loop_contents();
    }
    __atomic_store_n(&dcfStartPending, false, __ATOMIC_RELEASE);
    if (!transmitter.active() && transmitter.error()) {
        dcfFault = true;
        dcfEnabled = false;
    }
}

#if HGA_TUNING_EEPROM_ENABLED
/**
 * @brief Érvényesíti, törli vagy elmenti a függő HGA-hangolást.
 *
 * A flash-művelet előtt szünetelteti a vételt, majd az eredménytől
 * függetlenül újraindítja. Egy ciklusban nem ír a már megkísérelt
 * menübeállítás-mentés után.
 * @param now A főciklus monoton időpontja milliszekundumban.
 * @param menuSaveAttemptedNow Igaz, ha ebben a ciklusban már történt menümentési kísérlet.
 */
void serviceTuningMaintenance(uint32_t now, bool menuSaveAttemptedNow) {
    if (savePending && (!confirmation.valid(time_us_64() / 1000U) || !receiver.calibrationReady() || receiver.lowFrequency() != pendingFrequency)) {
        savePending = false;
    }
    if (!menuSaveAttemptedNow && tuningClearPending && !transmitter.active() && !dcfPaused && HgaSampling::pauseForMaintenance(receiver, now)) {
        const bool cleared = HgaCalibration::clear();
        HgaSampling::resumeAfterMaintenance();
        tuningClearPending = false;
        savePending = false;
        if (cleared) {
            savedFrequency = 0;
            calibrationError = false;
            receiver.restartTuning();
            confirmation.invalidateSynchronization();
            lastConfirmation = HgaConfirmationResult::PENDING;
#ifdef __DEBUG__
            calibrationStatus = "TOROLVE";
#endif
        } else {
            calibrationError = true;
#ifdef __DEBUG__
            calibrationStatus = "TORLESI_HIBA";
#endif
        }
    }
    if (!menuSaveAttemptedNow && savePending && !transmitter.active() && !dcfPaused && !tuningClearPending && (!saveAttempted || now - lastSaveAttempt >= 60000U) && HgaSampling::pauseForMaintenance(receiver, now)) {
        const bool saved = HgaCalibration::save(pendingFrequency);
        HgaSampling::resumeAfterMaintenance();
        saveAttempted = true;
        lastSaveAttempt = millis();
        if (saved) {
            savedFrequency = pendingFrequency;
            savePending = false;
            calibrationError = false;
#ifdef __DEBUG__
            calibrationStatus = "MENTVE";
#endif
        } else {
            savedFrequency = 0;
            calibrationError = true;
#ifdef __DEBUG__
            calibrationStatus = "MENTESI_HIBA";
#endif
        }
    }
}
#endif

/**
 * @brief Egy ciklusban kiszolgálja a működő vevőt és közzéteszi az állapotát.
 *
 * A minták és a menümentés után átadja a végrehajtást a függő DCF-indításnak;
 * csak ezután végez hangoláskarbantartást, feszültségmérést és állapotfrissítést.
 */
void serviceReadyReceiver() {
    const uint32_t overflows = serviceReceiverSamples();
    const bool menuSaveAttemptedNow = saveMenuSettingsWhenSafe(millis());
    waitForDcfStart();

    static bool supplyAttempted = false;
    static bool supplyValid = false;
    static uint32_t supplyMv = 0;
    static uint32_t lastSupplyAttempt = 0;
    const uint32_t now = millis();
    if (!dcfEnabled || dcfPaused || tuningClearPending || static_cast<int32_t>(now - dcfWait.nextStartMs()) < 0) {
        dcfPauseFailure = HgaPauseFailure::NONE;
    }
#if HGA_TUNING_EEPROM_ENABLED
    serviceTuningMaintenance(now, menuSaveAttemptedNow);
#endif
    (void)menuSaveAttemptedNow;
    if (!transmitter.active() && !dcfPaused && (!supplyAttempted || now - lastSupplyAttempt >= 60000U)) {
        const HgaSupplyResult result = HgaSampling::measureVsys(receiver, now, supplyMv);
        if (result != HgaSupplyResult::BUSY) {
            supplyAttempted = true;
            lastSupplyAttempt = millis();
            supplyValid = result == HgaSupplyResult::OK;
        }
    }
    prepareDcfIfReady(now);
    publishReceiverState(now, overflows, supplyAttempted, supplyValid, supplyMv);
#ifdef __DEBUG__
    queueBroadcast();
#endif
}

/**
 * @brief Mintavételi hiba esetén frissíti a kijelzett állapotot és a diagnosztikát.
 *
 * A menübeállítások mentését ilyenkor is kiszolgálja, majd a 0. mag
 * feldolgozási jelzését feloldja és röviden vár.
 */
void serviceUnavailableReceiver() {
    saveMenuSettingsWhenSafe(millis());
    __atomic_store_n(&dcfProcessing, false, __ATOMIC_RELEASE);
    const Dcf77StatusInput dcfInput = {dcfEnabled, dcfFault || dcfInvalidTime, false, 0, millis(), dcfWait.nextStartMs(), false};
    DisplayState state = {};
    state.dcfEnabled = dcfEnabled;
    state.dcfError = dcfFault;
    state.dcfInterval = dcfInterval;
    state.tuningClearPending = tuningClearPending;
    state.settingsError = menuSettingsError;
    state.settingsPending = menuSavePending;
    state.dcfStatus = dcf77Status(dcfInput);
    publishUnavailableDisplayState(state);
#ifdef __DEBUG__
    static uint32_t lastFailureMessageMs = 0;
    if (millis() - lastFailureMessageMs >= 5000U) {
        lastFailureMessageMs = millis();
        const char message[] = "Hiba: a HGA-mintavételezés nem működik.\n";
        if (pendingPosition == pendingLength) {
            memcpy(pendingLog, message, sizeof(message) - 1U);
            pendingLength = sizeof(message) - 1U;
            pendingPosition = 0;
        } else {
            ++droppedLogs;
        }
    }
#endif
    delay(100);
}
} // namespace

/**
 * @brief A core-0 inicializálása.
 *
 * Az adókimenetet elsőként alacsonyra állítja; a hardveres lehúzás is szükséges.
 */
void setup() {
    const uint32_t bootMs = millis();
    transmitterReady = transmitter.begin();
    dcfFault = !transmitterReady;
    initializeInterCoreMemory();
#ifdef __DEBUG__
    Serial.begin(115200);
#endif
    const MenuSettingsResult menuStored = MenuSettings::begin(menuSettings);
    if (menuStored == MenuSettingsResult::INVALID) {
        menuSettingsError = true;
#ifdef __DEBUG__
        menuSettingsStatus = "SERULT";
#endif
    } else if (menuStored == MenuSettingsResult::VALID) {
#ifdef __DEBUG__
        menuSettingsStatus = "BETOLTVE";
#endif
    }
    savedMenuSettings = menuSettings;
    dcfInterval = menuSettings.dcfInterval;
    dcfWait.begin(bootMs, dcfInterval);
    dcfEnabled = transmitterReady && menuSettings.dcfEnabled;
#if HGA_TUNING_EEPROM_ENABLED
    const HgaCalibrationResult stored = HgaCalibration::begin(savedFrequency);
    if (stored == HgaCalibrationResult::VALID && receiver.loadCalibration(savedFrequency)) {
#ifdef __DEBUG__
        calibrationStatus = "BETOLTVE";
#endif
    } else if (stored == HgaCalibrationResult::INVALID || stored == HgaCalibrationResult::VALID) {
        savedFrequency = 0;
        calibrationError = true;
#ifdef __DEBUG__
        calibrationStatus = "SERULT";
#endif
    }
#endif
    samplingReady = HgaSampling::begin();
    if (samplingReady) {
        receiver.setAgcEnabled(menuSettings.agcEnabled);
    }
    publishDisplayInitialization(samplingReady, menuSettingsError, menuSavePending);
}

/**
 * @brief A core-0 ciklusa: menüparancsot kezel és kiszolgálja a vevő állapotát.
 */
void loop() {
    __atomic_store_n(&dcfProcessing, true, __ATOMIC_RELEASE);
    processPendingMenuCommand();
    handleDcfReceptionTransitions();
    if (samplingReady) {
        serviceReadyReceiver();
    } else {
        serviceUnavailableReceiver();
    }
#ifdef __DEBUG__
    flushLog();
#endif
}
