/**
 * @file Dcf77Transmitter.cpp
 * @brief PWM-vivő és hardveres riasztással ütemezett DCF77-impulzusok.
 */
#include "Dcf77Transmitter.h"

#include <hardware/clocks.h>
#include <hardware/gpio.h>
#include <hardware/pwm.h>
#include <hardware/sync.h>
#include <hardware/timer.h>
#include <pico/time.h>
#include <string.h>

#include "BoardPins.h"

namespace {
constexpr uint32_t CARRIER_FREQUENCY_HZ = 77500U;  // A DCF77 névleges vivőfrekvenciája.
constexpr uint32_t MIN_PWM_PERIOD_TICKS = 20U;     // Legalább ennyi órajel kell az 5%-os impulzushoz.
constexpr uint16_t NORMAL_DUTY_DIVISOR = 2U;       // Normál vivőnél 50%-os a PWM-kitöltés.
constexpr uint16_t REDUCED_DUTY_DIVISOR = 20U;     // Csökkentéskor kb. 5%-os a PWM-kitöltés.
constexpr uint64_t SECOND_US = 1000000U;           // Egy másodperc mikroszekundumban.
constexpr uint64_t ZERO_PULSE_US = 100000U;        // A nulla bit csökkentésének hossza: 100 ms.
constexpr uint64_t ONE_PULSE_US = 200000U;         // Az egyes bit csökkentésének hossza: 200 ms.
constexpr uint64_t MAX_ALARM_DELAY_US = 10000U;    // 10 ms-nál nagyobb időzítési késés hibát jelez.
constexpr uint64_t START_RETRY_INTERVAL_US = 173U; // Nem egész számú ADC-mintaperiódus a próbák között.
constexpr uint64_t START_RETRY_WINDOW_US = 3000U;  // A perchatár után legfeljebb ennyi ideig próbálkozik.
} // namespace

Dcf77Transmitter *Dcf77Transmitter::instance_ = nullptr;

/**
 * @brief Biztonságos alapállapotba helyezi a kimenetet és lefoglalja az időzítőt.
 *
 * A PWM-periódust a rendszerórajelből a legközelebbi egész értékre kerekíti.
 * Az adás nem indul el; sikertelen foglaláskor a kimenet alacsony marad.
 * Csak a 0. magon, egyetlen adópéldányon hívható.
 * @return Igaz, ha a PWM-periódus megfelelő és van szabad hardveres riasztás.
 */
bool Dcf77Transmitter::begin() {

    // PWM kimenet alapállapotba helyezése és inicializálása.
    gpio_init(BoardPins::DCF_OUTPUT);
    gpio_put(BoardPins::DCF_OUTPUT, false);
    gpio_set_dir(BoardPins::DCF_OUTPUT, GPIO_OUT);

    // PWM-periódus kiszámítása a rendszerórajel alapján
    const uint32_t period = (clock_get_hz(clk_sys) + CARRIER_FREQUENCY_HZ / 2U) / CARRIER_FREQUENCY_HZ;

    // Ellenőrizzük, hogy a PWM-periódus megfelel-e a minimum követelményeknek és van-e szabad példány
    if (period < MIN_PWM_PERIOD_TICKS || period > UINT16_MAX || instance_ != nullptr) {
        return false;
    }

    // Hardveres riasztás lefoglalása
    alarm_ = hardware_alarm_claim_unused(false);
    if (alarm_ < 0) {
        return false;
    }
    period_ = static_cast<uint16_t>(period);
    instance_ = this;

    // Hardveres riasztás callback beállítása
    hardware_alarm_set_callback(static_cast<unsigned>(alarm_), alarmCallback);
    return true;
}

/**
 * @brief Előkészíti a PWM-vivőt és az első perchatárra ütemezi az adást.
 *
 * Az előre elkészített bitekről másolat készül; a kimenet az első eseményig
 * alacsony. Az adás engedélyezését és az idő megbízhatóságát a hívó vizsgálja.
 * @param startUs Az első másodperchatár jövőbeli, monoton ideje mikroszekundumban.
 * @param frames Az öt teljes adási perc előzetesen ellenőrzött adatbitjei.
 * @param startGuard A perchatáron futó, az átkapcsolást is végző
 *        megszakításbiztos ellenőrzés; paramétere az utolsó próbánál igaz.
 * @return Igaz, ha az adó készen áll és az első időpont ütemezése sikerült.
 */
bool Dcf77Transmitter::start(uint64_t startUs, const uint8_t (&frames)[Dcf77Schedule::MINUTES][Dcf77Schedule::FRAME_BITS], bool (*startGuard)(bool finalAttempt)) {

    // Ellenőrizzük az előfeltételeket: érvényes riasztás, inaktív állapot, létező startGuard és jövőbeli időpont.
    if (alarm_ < 0 || active_ || !startGuard || startUs <= time_us_64()) {
        return false;
    }

    memcpy(frames_, frames, sizeof(frames_));
    startGuard_ = startGuard;

    // PWM inicializálása és konfigurálása.
    const uint slice = pwm_gpio_to_slice_num(BoardPins::DCF_OUTPUT);
    pwm_set_enabled(slice, false);
    pwm_set_clkdiv_int_frac(slice, 1, 0); // rendszerórajel, törtrész nélkül.
    pwm_set_wrap(slice, period_ - 1U);
    pwm_set_gpio_level(BoardPins::DCF_OUTPUT, 0);            // Kezdetben alacsony szint.
    pwm_set_counter(slice, 0);                               // PWM számlálót nullázzuk.
    gpio_set_function(BoardPins::DCF_OUTPUT, GPIO_FUNC_PWM); // GPIO-t PWM funkcióra állítjuk.
    pwm_set_enabled(slice, true);                            // PWM engedélyezése.

    second_ = 0;
    boundaryUs_ = startUs;
    boundary_ = true;
    error_ = false;
    active_ = true;
    schedule(startUs);
    return active_;
}

/**
 * @brief Megszakítja az adást és a kimenetet alacsony GPIO-szintre állítja.
 *
 * A riasztást törli és a PWM-szeletet letiltja. Az időzítési hibajelzést
 * megtartja, hogy a hívó a leállás okát később kiolvashassa.
 */
void Dcf77Transmitter::stop() {

    // A riasztás és a PWM kimenet leállítását megszakításokkal védjük.
    const uint32_t interrupts = save_and_disable_interrupts();

    // A riasztás és a PWM kimenet leállítását megszakításokkal védjük.
    if (alarm_ >= 0) {
        hardware_alarm_cancel(static_cast<unsigned>(alarm_));
    }

    // A PWM kimenetet alapállapotba helyezzük és letiltjuk.
    gpio_set_function(BoardPins::DCF_OUTPUT, GPIO_FUNC_SIO);
    gpio_put(BoardPins::DCF_OUTPUT, false);
    gpio_set_dir(BoardPins::DCF_OUTPUT, GPIO_OUT);
    pwm_set_enabled(pwm_gpio_to_slice_num(BoardPins::DCF_OUTPUT), false);

    active_ = false;

    // A hardveres riasztás és a PWM kimenet leállítása után visszaállítjuk az megszakításokat.
    restore_interrupts(interrupts);
}

/**
 * @brief A lefoglalt hardveres riasztás megszakítását az adópéldányhoz irányítja.
 * @param alarm A Pico SDK által átadott hardveres riasztás sorszáma.
 */
void Dcf77Transmitter::alarmCallback(unsigned int alarm) {

    // Ellenőrizzük, hogy az esemény a megfelelő példányhoz tartozik-e.
    if (instance_ && instance_->alarm_ == static_cast<int>(alarm)) {
        instance_->onAlarm();
    }
}

/**
 * @brief Abszolút időpontra állítja a következő hardveres riasztást.
 *
 * Ha az időpont már elmúlt vagy az ütemezés közben lekésetté vált,
 * hibát jelez és azonnal leállítja a kimenetet.
 * @param targetUs A következő esemény rendszerindítás óta eltelt ideje mikroszekundumban.
 */
void Dcf77Transmitter::schedule(uint64_t targetUs) {
    eventUs_ = targetUs;

    // Megpróbáljuk beállítani a hardveres riasztást a célidőpontra.
    if (hardware_alarm_set_target(static_cast<unsigned>(alarm_), from_us_since_boot(targetUs))) {
        error_ = true;
        stop();
    }
}

/**
 * @brief A másodperchatárokon és a csökkentett impulzusok végén lépteti az adót.
 *
 * A bitek szerint 100 vagy 200 ms-ig csökkenti a PWM-kitöltést; a perc
 * 59. másodpercében nem csökkent. A kezdő ellenőrzést rövid ideig újrapróbálja,
 * az impulzusokat a sikeres átkapcsoláshoz időzíti. A túl későn kiszolgált
 * riasztás és az ötödik perc vége egyaránt leállítja az adást.
 */
void Dcf77Transmitter::onAlarm() {
    if (!active_) {
        return;
    }

    // Ellenőrizzük, hogy a riasztás nem késett-e túl sokat.
    if (time_us_64() > eventUs_ + MAX_ALARM_DELAY_US) {
        error_ = true;
        stop();
        return;
    }

    // Kezdő ellenőrzés a boundary és startGuard esetén.
    if (boundary_ && second_ == 0 && startGuard_) {
        const uint64_t nowUs = time_us_64();
        if (nowUs > boundaryUs_ + MAX_ALARM_DELAY_US) {
            error_ = true;
            stop();
            return;
        }
        const bool finalAttempt = nowUs + START_RETRY_INTERVAL_US >= boundaryUs_ + START_RETRY_WINDOW_US;
        if (!startGuard_(finalAttempt)) {
            if (finalAttempt) {
                stop();
            } else {
                schedule(time_us_64() + START_RETRY_INTERVAL_US);
            }
            return;
        }
        startGuard_ = nullptr;
        const uint64_t startedUs = time_us_64();
        if (startedUs > boundaryUs_ + MAX_ALARM_DELAY_US) {
            error_ = true;
            stop();
            return;
        }
        boundaryUs_ = startedUs;
    }

    // Ha a boundary aktív, kezeljük a perc és másodperc logikát.
    if (boundary_) {

        // Ellenőrizzük, hogy a másodperc még a kereten belül van-e.
        if (second_ >= Dcf77Schedule::MINUTES * Dcf77Schedule::SECONDS_PER_MINUTE) {
            stop();
            return;
        }

        // Meghatározzuk az aktuális pozíciót a perc keretében.
        const uint8_t position = second_ % Dcf77Schedule::SECONDS_PER_MINUTE;
        if (position == Dcf77Schedule::FRAME_BITS) {

            // Ha elértük a keret végét, állítsuk a PWM-et normál szintre és lépjünk a következő másodpercre.
            pwm_set_gpio_level(BoardPins::DCF_OUTPUT, period_ / NORMAL_DUTY_DIVISOR);
            ++second_;
            boundaryUs_ += SECOND_US;
            schedule(boundaryUs_);

        } else {
            // Ha még nem értük el a keret végét, állítsuk a PWM-et csökkentett szintre és ütemezzük a következő impulzust.
            pwm_set_gpio_level(BoardPins::DCF_OUTPUT, (period_ + REDUCED_DUTY_DIVISOR / 2U) / REDUCED_DUTY_DIVISOR);
            boundary_ = false;
            const uint8_t bit = frames_[second_ / Dcf77Schedule::SECONDS_PER_MINUTE][position];
            schedule(boundaryUs_ + (bit ? ONE_PULSE_US : ZERO_PULSE_US));
        }

    } else {
        // Ha a boundary nem aktív, állítsuk a PWM-et normál szintre és lépjünk a következő másodpercre.
        pwm_set_gpio_level(BoardPins::DCF_OUTPUT, period_ / NORMAL_DUTY_DIVISOR);
        ++second_;
        boundary_ = true;
        boundaryUs_ += SECOND_US;
        schedule(boundaryUs_);
    }
}
