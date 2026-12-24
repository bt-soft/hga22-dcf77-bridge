/**
 * @file defines.h
 * @brief A vevő és a hardver beállításai.
 */
#pragma once

// Soros log
#ifndef __DEBUG__
// #define __DEBUG__
#endif

// A megerősített hangolás a Pico flash-alapú EEPROM-emulációjába menthető.
#define HGA_AUTO_TUNE_ENABLED 1
#define HGA_TUNING_EEPROM_ENABLED 1

// A 8 kHz-es mintavételezéshez tartozó névleges lekevert frekvenciák.
#define HGA_SAMPLE_RATE_HZ 8000U
#define HGA_LOW_FREQUENCY_DEFAULT 1900
#define HGA_HIGH_FREQUENCY_OFFSET_DEFAULT 340
#define HGA_AUTO_TUNE_SCORE_THRESHOLD 256UL
#define HGA_DECODER_ENERGY_THRESHOLD 20L
#define HGA_ADAPTIVE_RELAXATION_PERCENT 95U
// A 3,3 V-os középfrekvenciás kimenet közvetlen ADC0-bemenetére vonatkozó,
// a Nano arányos ADC-tartományából átvett kísérleti értékek.
#define HGA_AGC_LOW_ENERGY 8000L
#define HGA_AGC_HIGH_ENERGY 16000L

// A Pico ADC_VREF névleges referencia.
#define HGA_ADC_REFERENCE_MV 3300UL // Pico ADC névleges referencia 3,3 V

// VSYS-mérés: eredeti Pico beépített osztója vagy Pico Klón esetén a külső 33 kΩ / 15 kΩ osztó.
#define HGA_VSYS_PICO_INTERNAL 0               // Eredeti Pico beépített osztó
#define HGA_VSYS_EXTERNAL_ADC2 1               // Külső 33 kΩ / 15 kΩ  (R23 / R24)osztó ADC2-re kötve
#define HGA_VSYS_SOURCE HGA_VSYS_EXTERNAL_ADC2 // Alapértelmezett VSYS-forrás: külső osztó ADC2-re kötve

#if HGA_VSYS_SOURCE != HGA_VSYS_PICO_INTERNAL && HGA_VSYS_SOURCE != HGA_VSYS_EXTERNAL_ADC2
#error "A HGA_VSYS_SOURCE érvénytelen; válassz támogatott VSYS-mérést."
#endif

// Az AGC-ágak engedélyezése.
#define HGA_AGC_ENABLED 1
