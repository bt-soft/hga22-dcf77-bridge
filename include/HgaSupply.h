/**
 * @file HgaSupply.h
 * @brief A leosztott VSYS-feszültség számítása.
 */
#pragma once

#include <stdint.h>

#include "defines.h"

/**
 * @brief A 12 bites ADC-mintából és az ADC referenciafeszültségéből VSYS-t számol.
 *
 * A kiválasztott ADC-bemenethez tartozó névleges ellenállásosztóval számol:
 * az eredeti Pico beépített, vagy a külső 33 kΩ / 15 kΩ-os osztójával.
 * A számítás a telítetlen bemenetet, pontos osztót és ismert referenciát
 * feltételezi; a fizikai ADC és az ellenállások hibáit nem korrigálja.
 *
 * @param adcCode A 12 bites ADC-kód, 0 és 4095 között.
 * @param referenceMv Az ADC_VREF feszültsége millivoltban.
 * @return A számított VSYS-feszültség millivoltban.
 */
inline uint32_t hgaVsysMillivolts(uint16_t adcCode, uint32_t referenceMv) {
    constexpr uint32_t ADC_MAX_CODE = 4095U; // A 12 bites ADC maximális kódja.
#if HGA_VSYS_SOURCE == HGA_VSYS_PICO_INTERNAL
    constexpr uint32_t UPPER_RESISTOR_KOHM = 200U; // Az eredeti Pico VSYS felőli ellenállása.
    constexpr uint32_t LOWER_RESISTOR_KOHM = 100U; // Az eredeti Pico föld felőli ellenállása.
#else
    constexpr uint32_t UPPER_RESISTOR_KOHM = 33U; // A külső osztó VSYS felőli ellenállása.
    constexpr uint32_t LOWER_RESISTOR_KOHM = 15U; // A külső osztó föld felőli ellenállása.
#endif

    constexpr uint32_t DENOMINATOR = ADC_MAX_CODE * LOWER_RESISTOR_KOHM;
    const uint64_t numerator = static_cast<uint64_t>(adcCode) * referenceMv * (UPPER_RESISTOR_KOHM + LOWER_RESISTOR_KOHM);
    return static_cast<uint32_t>((numerator + DENOMINATOR / 2U) / DENOMINATOR);
}
