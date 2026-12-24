/**
 * @file HgaSampling.cpp
 * @brief A Pico kísérleti, megszakításos HGA22-mintavételezése.
 */
#include "HgaSampling.h"

#include <Arduino.h>
#include <hardware/adc.h>
#include <hardware/clocks.h>
#include <hardware/gpio.h>
#include <hardware/irq.h>
#include <hardware/pwm.h>
#include <hardware/sync.h>
#include <pico/time.h>

#include "BoardPins.h"
#include "HgaAgc.h"
#include "HgaSupply.h"
#include "defines.h"

namespace {
constexpr uint16_t QUEUE_SIZE = 1024;           // A körpuffer mérete, kettő hatványa.
constexpr uint16_t QUEUE_MASK = QUEUE_SIZE - 1; // A körpufferindex körbefordításához használt maszk.
constexpr uint32_t ADC_SAMPLE_RATE_HZ = HGA_SAMPLE_RATE_HZ; // A HGA-jel mintavételi frekvenciája.
constexpr uint32_t ADC_CONVERSION_CYCLES = 96U; // A Pico ADC egy konverziójának minimális órajelciklusai.
constexpr uint32_t ADC_MIN_CLOCK_HZ = ADC_SAMPLE_RATE_HZ * ADC_CONVERSION_CYCLES;
constexpr uint32_t ADC_MAX_CLOCK_HZ = 500000000U; // A beállításnál elfogadott felső órajelhatár.
constexpr uint8_t HGA_ADC_CHANNEL = 0U;           // GPIO26 / ADC0: HGA-vétel.
constexpr uint16_t ADC_FIFO_THRESHOLD = 1U;       // Ennyi mintánál jelez a FIFO-megszakítás.
constexpr uint8_t VSYS_SAMPLE_COUNT = 8U;         // A VSYS-átlaghoz felhasznált minták száma.
constexpr uint64_t ADC_STOP_TIMEOUT_US = 1000U;   // Az utolsó konverzió befejezésének határideje.

constexpr uint32_t MIXER_FREQUENCY_NUMERATOR_HZ = 400000U; // A 400000/3 Hz-es keverőjel számlálója.
constexpr uint32_t MIXER_FREQUENCY_DENOMINATOR = 3U;       // A keverőjel frekvenciájának nevezője.
constexpr uint32_t PWM_DIVIDER_FRACTION_SCALE = 16U;       // A PWM órajelosztó tört részének nevezője.
constexpr uint8_t MIXER_PWM_DIVIDER_INTEGER = 1U;          // A keverő PWM-órajelosztójának egész része.
constexpr uint8_t MIXER_PWM_DIVIDER_FRACTION = 4U;         // A keverő PWM-órajelosztójának tört része.
constexpr uint32_t PWM_PERIOD_MIN = 2U;                    // Az 50%-os kitöltéshez szükséges legkisebb periódus.
constexpr uint32_t PWM_PERIOD_MAX = 65536U;                // A 16 bites PWM-számláló legnagyobb periódusa.

#ifdef __DEBUG__
constexpr uint8_t OVERFLOW_REASON_ADC_FIFO = 1U;       // Az ADC FIFO túlcsordult.
constexpr uint8_t OVERFLOW_REASON_SAMPLE_QUEUE = 2U;   // A szoftveres mintapuffer megtelt.
constexpr uint8_t OVERFLOW_REASON_ADC_CONVERSION = 4U; // Az ADC-konverzió hibás vagy időtúllépés történt.
#endif

volatile uint8_t samples[QUEUE_SIZE];
volatile uint16_t writeIndex = 0;
volatile uint16_t readIndex = 0;
volatile bool overflow = false;
uint32_t overflows = 0;
#ifdef __DEBUG__
volatile uint8_t pendingReasons = 0;
volatile uint16_t queuePeak = 0;
uint8_t reportReasons = 0;
uint8_t sampleMin = UINT8_MAX;
uint8_t sampleMax = 0;
bool haveSamples = false;
#endif

/**
 * @brief Az ADC FIFO-ból kiolvassa az érkező mintákat a körpufferbe.
 *
 * FIFO- vagy puffer-túlcsordulás után a további mintákat a feldolgozó
 * alaphelyzetbe állításáig eldobja.
 */
void adcInterrupt() {
    if (adc_hw->fcs & ADC_FCS_OVER_BITS) {
        adc_hw->fcs |= ADC_FCS_OVER_BITS;
        overflow = true;
#ifdef __DEBUG__
        pendingReasons |= OVERFLOW_REASON_ADC_FIFO;
#endif
    }
    while (!adc_fifo_is_empty()) {
        const uint16_t raw = adc_fifo_get();
        if (raw & ADC_FIFO_ERR_BITS) {
            overflow = true;
#ifdef __DEBUG__
            pendingReasons |= OVERFLOW_REASON_ADC_CONVERSION;
#endif
        }
        const uint8_t sample = static_cast<uint8_t>(raw);
        if (overflow) {
            continue;
        }
        const uint16_t next = (writeIndex + 1U) & QUEUE_MASK;
        if (next == readIndex) {
            overflow = true;
#ifdef __DEBUG__
            pendingReasons |= OVERFLOW_REASON_SAMPLE_QUEUE;
#endif
        } else {
            samples[writeIndex] = sample;
            writeIndex = next;
#ifdef __DEBUG__
            const uint16_t queued = (next - readIndex) & QUEUE_MASK;
            if (queued > queuePeak) {
                queuePeak = queued;
            }
#endif
        }
    }
}

} // namespace

/**
 * @brief Beállítja az AGC-lábakat, a keverő PWM-jét és a 8 kHz-es ADC-mintavételt.
 *
 * A metódus a 0. magon lefoglalja az ADC FIFO-megszakítását.
 * @return Igaz, ha az órajelek és a PWM beállításai elfogadhatók.
 */
bool HgaSampling::begin() {

    // Ellenőrizzük az ADC és a PWM órajeleit.
    const uint32_t adcClock = clock_get_hz(clk_adc);
    // Ellenőrizzük a rendszerórajel értékét is.
    const uint32_t systemClock = clock_get_hz(clk_sys);

    // Periódus = rendszerórajel / (PWM-osztó × 400000/3 Hz), egészre kerekítve.
    constexpr uint32_t PERIOD_NUMERATOR = PWM_DIVIDER_FRACTION_SCALE * MIXER_FREQUENCY_DENOMINATOR;
    constexpr uint32_t PERIOD_DENOMINATOR = MIXER_FREQUENCY_NUMERATOR_HZ * (PWM_DIVIDER_FRACTION_SCALE * MIXER_PWM_DIVIDER_INTEGER + MIXER_PWM_DIVIDER_FRACTION);
    const uint32_t pwmPeriod = static_cast<uint32_t>((static_cast<uint64_t>(systemClock) * PERIOD_NUMERATOR + PERIOD_DENOMINATOR / 2U) / PERIOD_DENOMINATOR);

    // Ellenőrizzük, hogy az ADC és a PWM órajelek a megengedett tartományban vannak-e.
    if (adcClock < ADC_MIN_CLOCK_HZ || adcClock > ADC_MAX_CLOCK_HZ || pwmPeriod < PWM_PERIOD_MIN || pwmPeriod > PWM_PERIOD_MAX) {
        return false;
    }

    // Inicializáljuk az AGC-lábakat.
    const uint8_t pins[] = {BoardPins::HGA_AGC_0,  // AGC 0 láb
                            BoardPins::HGA_AGC_1,  // AGC 1 láb
                            BoardPins::HGA_AGC_2}; // AGC 2 láb
    for (uint8_t pin : pins) {
        gpio_init(pin);
        gpio_put(pin, false);
        gpio_disable_pulls(pin);
    }

    // Alkalmazzuk a maximális AGC-erősítést.
    HgaAgc::applyGain(HGA_AGC_MAX_GAIN_INDEX);

    // Inicializáljuk a keverő PWM-jét.
    gpio_set_function(BoardPins::HGA_MIXER, GPIO_FUNC_PWM);
    const uint slice = pwm_gpio_to_slice_num(BoardPins::HGA_MIXER);
    pwm_set_enabled(slice, false);
    pwm_set_clkdiv_int_frac(slice, MIXER_PWM_DIVIDER_INTEGER, MIXER_PWM_DIVIDER_FRACTION);
    pwm_set_wrap(slice, static_cast<uint16_t>(pwmPeriod - 1U));
    pwm_set_gpio_level(BoardPins::HGA_MIXER, static_cast<uint16_t>(pwmPeriod / 2U)); // 50%-os kitöltés.
    pwm_set_enabled(slice, true);

    // Inicializáljuk az ADC-t.
    adc_init();
    adc_gpio_init(BoardPins::HGA_ADC);
    adc_gpio_init(BoardPins::VSYS_ADC);
    adc_select_input(HGA_ADC_CHANNEL);
    adc_run(false);
    adc_fifo_drain();
    adc_hw->fcs |= ADC_FCS_OVER_BITS | ADC_FCS_UNDER_BITS;
    adc_fifo_setup(true, false, ADC_FIFO_THRESHOLD, true, true);
    adc_set_clkdiv(static_cast<float>(adcClock) / ADC_SAMPLE_RATE_HZ - 1.0f); // Az ADC-periódus az osztó értéke plusz egy.
    irq_set_exclusive_handler(ADC_IRQ_FIFO, adcInterrupt);
    adc_irq_set_enabled(true);
    irq_set_enabled(ADC_IRQ_FIFO, true);
    adc_run(true);
    return true;
}

/**
 * @brief Be- vagy kikapcsolja a HGA-vevő keverőjelének PWM-jét.
 *
 * Kikapcsoláskor a keverő lábát alacsony GPIO-szintre állítja; bekapcsoláskor
 * visszaadja a lábat a PWM-nek, és újraindítja a számlálót. A mintavételezés
 * indítása vagy szüneteltetése külön művelet, ez a metódus csak a 0. magon hívható.
 * @param enabled Igaz a keverőjel indításához, hamis a leállításához.
 */
void HgaSampling::setMixerEnabled(bool enabled) {
    const uint slice = pwm_gpio_to_slice_num(BoardPins::HGA_MIXER);
    if (enabled) {
        pwm_set_counter(slice, 0);
        gpio_set_function(BoardPins::HGA_MIXER, GPIO_FUNC_PWM);
        pwm_set_enabled(slice, true);
    } else {
        gpio_put(BoardPins::HGA_MIXER, false);
        gpio_set_dir(BoardPins::HGA_MIXER, GPIO_OUT);
        gpio_set_function(BoardPins::HGA_MIXER, GPIO_FUNC_SIO);
        pwm_set_enabled(slice, false);
    }
}

/**
 * @brief A pufferelt ADC-mintákat a dekódernek adja, és kezeli a mintavesztést.
 * @param[in,out] decoder A mintákat feldolgozó demodulátor.
 * @param[out] time A legutóbb dekódolt időtávirat; csak siker esetén módosul.
 * @param pauseRequested Opcionális atomi jelzés a mielőbbi, biztonságos visszatéréshez.
 * @return Igaz, ha ellenőrzött, de külön még nem megerősített időtávirat készült.
 */
bool HgaSampling::service(HgaSignalDecoder &decoder, HgaTime::Time &time, const bool *pauseRequested) {
    for (;;) {
        const uint32_t interruptState = save_and_disable_interrupts();
        if (overflow) {
            readIndex = writeIndex;
            overflow = false;
#ifdef __DEBUG__
            reportReasons |= pendingReasons;
            pendingReasons = 0;
#endif
            restore_interrupts(interruptState);
            ++overflows;
            decoder.reset();
            return false;
        }
        if (readIndex == writeIndex) {
            restore_interrupts(interruptState);
            return false;
        }
        const uint8_t sample = samples[readIndex];
        readIndex = (readIndex + 1U) & QUEUE_MASK;
        restore_interrupts(interruptState);
#ifdef __DEBUG__
        if (sample < sampleMin) {
            sampleMin = sample;
        }
        if (sample > sampleMax) {
            sampleMax = sample;
        }
        haveSamples = true;
#endif

        HgaTime::Time candidate;
        if (decoder.push(sample, millis(), candidate)) {
            time = candidate;
            return true;
        }
        if (pauseRequested && __atomic_load_n(pauseRequested, __ATOMIC_ACQUIRE)) {
            return false;
        }
    }
}

/**
 * @brief Visszaadja a felismert mintavesztési események összesített számát.
 * @return A feldolgozás kezdete óta észlelt események száma.
 */
uint32_t HgaSampling::overflowCount() { return overflows; }

#ifdef __DEBUG__
/**
 * @brief Átveszi és törli a feldolgozott ADC-minták időszakos szélsőértékeit.
 * @param[out] minimum A legkisebb 8 bites minta; csak siker esetén módosul.
 * @param[out] maximum A legnagyobb 8 bites minta; csak siker esetén módosul.
 * @return Igaz, ha az előző lekérdezés óta érkezett minta.
 */
bool HgaSampling::takeRange(uint8_t &minimum, uint8_t &maximum) {
    if (!haveSamples) {
        return false;
    }
    minimum = sampleMin;
    maximum = sampleMax;
    sampleMin = UINT8_MAX;
    sampleMax = 0;
    haveSamples = false;
    return true;
}

/**
 * @brief Átveszi és törli az előző lekérdezés óta mért legnagyobb sorfoglaltságot.
 * @return A körpufferben egyszerre várakozó minták maximális száma.
 */
uint16_t HgaSampling::takeQueuePeak() {
    const uint32_t interruptState = save_and_disable_interrupts();
    const uint16_t peak = queuePeak;
    queuePeak = 0;
    restore_interrupts(interruptState);
    return peak;
}

/**
 * @brief Átveszi és törli a jelentésre váró mintavesztési okok bitjeit.
 * @return Az ADC FIFO túlcsordulásának 1, a szoftverpuffer telítettségének 2,
 *         az ADC-konverziós hibának 4 felel meg; esemény nélkül nulla.
 */
uint8_t HgaSampling::takeOverflowReasons() {
    const uint8_t reasons = reportReasons;
    reportReasons = 0;
    return reasons;
}
#endif

/**
 * @brief Vételi szünetben és üres puffer mellett leállítja a mintavételezést.
 *
 * Csak a 0. mag hívhatja; siker után a hívónak újra kell indítania a vételt.
 * @param[in,out] decoder A vételi szünetet és a feldolgozási állapotot kezelő demodulátor.
 * @param now A szünet vizsgálatának monoton időpontja milliszekundumban.
 * @param[out] failure Opcionális mutató az észlelt akadályhoz; siker esetén NONE.
 * @return Igaz, ha a mintavétel leállt; egyébként a művelet később ismétlendő.
 */
bool HgaSampling::pauseForMaintenance(HgaSignalDecoder &decoder, uint32_t now, HgaPauseFailure *failure) {
    if (failure) {
        *failure = HgaPauseFailure::NONE;
    }
    if (!decoder.idle(now)) {
        if (failure) {
            *failure = HgaPauseFailure::DECODER_BUSY;
        }
        return false;
    }
    const uint32_t interruptState = save_and_disable_interrupts();
    if (overflow || readIndex != writeIndex || (adc_hw->fcs & ADC_FCS_OVER_BITS)) {
        if (failure) {
            *failure = overflow || (adc_hw->fcs & ADC_FCS_OVER_BITS) ? HgaPauseFailure::SAMPLE_ERROR : HgaPauseFailure::SAMPLES_QUEUED;
        }
        restore_interrupts(interruptState);
        return false;
    }
    irq_set_enabled(ADC_IRQ_FIFO, false);
    adc_irq_set_enabled(false);
    adc_run(false);
    restore_interrupts(interruptState);

    while (!(adc_hw->cs & ADC_CS_READY_BITS)) {
        tight_loop_contents();
    }
    if (adc_hw->fcs & ADC_FCS_OVER_BITS) {
        overflow = true;
#ifdef __DEBUG__
        pendingReasons |= OVERFLOW_REASON_ADC_FIFO;
#endif
    }
    while (!adc_fifo_is_empty()) {
        if (adc_fifo_get() & ADC_FIFO_ERR_BITS) {
            overflow = true;
#ifdef __DEBUG__
            pendingReasons |= OVERFLOW_REASON_ADC_CONVERSION;
#endif
        }
    }
    if (overflow) {
        if (failure) {
            *failure = HgaPauseFailure::SAMPLE_ERROR;
        }
        resumeAfterMaintenance();
        return false;
    }
    decoder.reset();
    return true;
}

/**
 * @brief A perchatáron leállítja a HGA-mintavételt a DCF-adáshoz.
 *
 * A függvény a 0. mag időzítő-megszakításában fut. A befejezett FIFO-mintákat
 * hibára ellenőrzi, és a várakozó mintákat csak sikeres leállításkor dobja el.
 * @param[out] failure A sikertelen átkapcsolás oka; siker esetén NONE.
 * @return Igaz, ha a mintavételezés és a keverőjel leállt.
 */
bool HgaSampling::pauseAtTransmissionBoundary(HgaPauseFailure &failure) {
    failure = HgaPauseFailure::NONE;
    const uint32_t interruptState = save_and_disable_interrupts();
    if (overflow || (adc_hw->fcs & ADC_FCS_OVER_BITS)) {
        failure = HgaPauseFailure::SAMPLE_ERROR;
        restore_interrupts(interruptState);
        return false;
    }
    irq_set_enabled(ADC_IRQ_FIFO, false);
    adc_irq_set_enabled(false);
    adc_run(false);
    const uint64_t deadlineUs = time_us_64() + ADC_STOP_TIMEOUT_US;
    while (!(adc_hw->cs & ADC_CS_READY_BITS) && time_us_64() < deadlineUs) {
        tight_loop_contents();
    }
    if (!(adc_hw->cs & ADC_CS_READY_BITS)) {
        overflow = true;
#ifdef __DEBUG__
        pendingReasons |= OVERFLOW_REASON_ADC_CONVERSION;
#endif
    }
    if (adc_hw->fcs & ADC_FCS_OVER_BITS) {
        overflow = true;
#ifdef __DEBUG__
        pendingReasons |= OVERFLOW_REASON_ADC_FIFO;
#endif
    }
    while (!adc_fifo_is_empty()) {
        if (adc_fifo_get() & ADC_FIFO_ERR_BITS) {
            overflow = true;
#ifdef __DEBUG__
            pendingReasons |= OVERFLOW_REASON_ADC_CONVERSION;
#endif
        }
    }
    if (overflow) {
        failure = HgaPauseFailure::SAMPLE_ERROR;
        resumeAfterMaintenance();
        restore_interrupts(interruptState);
        return false;
    }
    readIndex = writeIndex;
    setMixerEnabled(false);
    restore_interrupts(interruptState);
    return true;
}

/**
 * @brief Karbantartás után újraindítja az ADC FIFO-t és a HGA-mintavételezést.
 *
 * Csak a 0. magon, sikeres karbantartási vagy adási szünet után hívható.
 */
void HgaSampling::resumeAfterMaintenance() {
    adc_hw->fcs |= ADC_FCS_OVER_BITS | ADC_FCS_UNDER_BITS;
    adc_fifo_setup(true, false, ADC_FIFO_THRESHOLD, true, true);
    irq_clear(ADC_IRQ_FIFO);
    adc_irq_set_enabled(true);
    irq_set_enabled(ADC_IRQ_FIFO, true);
    adc_run(true);
}

/**
 * @brief Vételi szünetben megméri a VSYS feszültségét, majd újraindítja a HGA-vételt.
 *
 * A feszültség a beállított referencia és a névleges osztó alapján becslés.
 * Csak a 0. magon hívható.
 * @param[in,out] decoder A vételi szünetet és feldolgozást kezelő demodulátor.
 * @param now A szünet vizsgálatának monoton időpontja milliszekundumban.
 * @param[out] millivolts A számított VSYS millivoltban; csak siker esetén módosul.
 * @return A mérés eredménye vagy az újrapróbálás szükségessége.
 */
HgaSupplyResult HgaSampling::measureVsys(HgaSignalDecoder &decoder, uint32_t now, uint32_t &millivolts) {
    if (!pauseForMaintenance(decoder, now)) {
        return HgaSupplyResult::BUSY;
    }

    // ADC FIFO leürítése a VSYS méréshez.
    adc_fifo_setup(false, false, ADC_FIFO_THRESHOLD, false, false);

    // ADC bemenet kiválasztása a VSYS méréshez.
    adc_select_input(BoardPins::VSYS_ADC_CHANNEL);
    // Első dummy olvasás az ADC inicializálásához.
    (void)adc_read();

    // ADC mintavételezés a VSYS méréshez.
    bool valid = (adc_hw->cs & ADC_CS_ERR_BITS) == 0;

    // VSYS_SAMPLE_COUNT mintát veszünk a VSYS méréshez.
    uint32_t sum = 0;
    for (uint8_t i = 0; i < VSYS_SAMPLE_COUNT; ++i) {
        const uint16_t sample = adc_read();
        valid = valid && (adc_hw->cs & ADC_CS_ERR_BITS) == 0 && sample < ADC_RESULT_BITS;
        sum += sample;
    }

    // ADC bemenet visszaállítása a HGA méréshez.
    adc_select_input(HGA_ADC_CHANNEL);

    // ADC FIFO visszaállítása a HGA méréshez.
    resumeAfterMaintenance();

    if (!valid) {
        return HgaSupplyResult::ERROR;
    }

    // Átlag kiszámítása a VSYS méréshez.
    const uint16_t average = static_cast<uint16_t>((sum + VSYS_SAMPLE_COUNT / 2U) / VSYS_SAMPLE_COUNT);
    millivolts = hgaVsysMillivolts(average, HGA_ADC_REFERENCE_MV);
    return HgaSupplyResult::OK;
}
