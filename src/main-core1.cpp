/**
 * @file main-core1.cpp
 * @brief Az 1. mag kijelző- és gombkezelése.
 */
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <Arduino.h>
#include <SPI.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "BoardPins.h"
#include "Dcf77Schedule.h"
#include "defines.h"
#include "inter-core-memory.h"

// Core-1 állapot és konfiguráció.
// Azért tesszük külön namespace-be, hogy a core-1 állapot és konfigurációja elkülönüljön a core-0-tól.
namespace {
constexpr uint32_t BUTTON_DEBOUNCE_MS = 30U; // Ennyi ideig kell stabilnak lennie a gombjelnek.
constexpr uint8_t BUTTON_COUNT = 3;          // A menüt kezelő fizikai gombok száma.

// Menü sorszámok.
constexpr uint8_t MENU_AGC = 0;                     // Az AGC menüpontjának sorszáma.
constexpr uint8_t MENU_DCF = 1;                     // A DCF kapcsolójának menüpontja.
constexpr uint8_t MENU_INTERVAL = 2;                // Az adási időköz menüpontja.
constexpr uint8_t MENU_CLEAR_TUNING = 3;            // A hangolás törlésének menüpontja.
constexpr uint8_t MENU_EXIT = 4;                    // A menüből kilépő menüpont.
constexpr uint8_t MENU_ITEM_COUNT = MENU_EXIT + 1U; // A menüpontok teljes száma.
constexpr uint8_t MENU_AREA_Y = 85;                 // A menüterület felső széle.
constexpr uint8_t MENU_ROW_X = 4;                   // A menüsorok bal széle.
constexpr uint8_t MENU_ROW_Y = 88;                  // Az első menüsor felső széle.
constexpr uint8_t MENU_ROW_HEIGHT = 10;             // A menüsorok távolsága pixelben.
constexpr uint8_t MENU_VISIBLE_ITEMS = 4;           // Egyszerre megjelenő menüpontok száma.

// Kijelzőmezők és karakterpozíciók.
constexpr uint8_t DISPLAY_WIDTH = 128;                                                                                // A kijelző szélessége pixelben.
constexpr uint8_t DISPLAY_HEIGHT = 128;                                                                               // A kijelző magassága pixelben.
constexpr uint8_t DISPLAY_CHARACTER_WIDTH = 6;                                                                        // A beépített betű egy karakterének szélessége pixelben.
constexpr uint8_t DISPLAY_CHARACTER_HEIGHT = 8;                                                                       // A beépített betű egy karakterének magassága pixelben.
constexpr uint8_t DATE_ROW_X = 4;                                                                                     // A dátumsor bal szélének helye pixelben.
constexpr uint8_t DATE_ROW_Y = 56;                                                                                    // A dátumsor felső helye pixelben.
constexpr uint8_t STATUS_ROW_Y = 65;                                                                                  // A hiba- és mentési jelzés felső helye pixelben.
constexpr uint8_t MEASUREMENTS_ROW_Y = 75;                                                                            // Az AGC és az SNR sorának felső helye pixelben.
constexpr size_t DATE_TEXT_WIDTH = sizeof("0000-00-00") - 1U;                                                         // A dátum karaktereinek száma.
constexpr size_t WEEKDAY_FIELD_WIDTH = (DISPLAY_WIDTH - DATE_ROW_X) / DISPLAY_CHARACTER_WIDTH - DATE_TEXT_WIDTH - 1U; // A napnévnek fenntartott karakterek száma.

// UI frissítési ütemezése.
constexpr uint32_t UI_LOOP_DELAY_MS = 10U; // A gombok és a kijelző frissítési üteme.

/**
 * @brief Egy kijelzőmező előző tartalma a változatlan karakterek megőrzéséhez.
 */
struct DisplayField {
    char text[21] = {};
    uint16_t color = ST77XX_BLACK;
    uint16_t background = ST77XX_BLACK;
    uint8_t size = 0;
};

/** @brief A kijelző objektuma. */
Adafruit_ST7735 display(&SPI, BoardPins::DISPLAY_CS, BoardPins::DISPLAY_DC, BoardPins::DISPLAY_RESET);

/** @brief A hét napjainak nevei. */
constexpr const char *WEEKDAYS[] = {"Hetfo", "Kedd", "Szerda", "Csutortok", "Pentek", "Szombat", "Vasarnap"};

/**
 * @brief Csak a megváltozott karaktereket írja át egy egysoros kijelzőmezőben.
 *
 * A beépített betűkészlet átlátszatlan háttere törli a korábbi
 * karaktereket. Méretváltáskor egyszer törli a nagyobb betűméret területét.
 * A szöveget a jobb képernyőszélnél csonkolja.
 *
 * @param[in,out] field A mező korábban megjelenített szövege és formázása.
 * @param x A mező bal oldali koordinátája pixelben.
 * @param y A mező felső koordinátája pixelben.
 * @param size A beépített betűkészlet nagyítása: 1, 2 vagy 3.
 * @param color A szöveg RGB565 formátumú színe.
 * @param text A megjelenítendő, nullával lezárt szöveg.
 * @param background A szöveg RGB565 formátumú háttérszíne.
 */
void drawField(DisplayField &field, uint8_t x, uint8_t y, uint8_t size, uint16_t color, const char *text, uint16_t background = ST77XX_BLACK) {
    if (field.size != 0 && field.size != size) {
        const uint8_t height = DISPLAY_CHARACTER_HEIGHT * (field.size > size ? field.size : size);
        display.fillRect(x, y, DISPLAY_WIDTH - x, height, background);
        field.text[0] = '\0';
    }

    const size_t width = (DISPLAY_WIDTH - x) / (DISPLAY_CHARACTER_WIDTH * size);
    const size_t oldLength = strlen(field.text);
    size_t newLength = strlen(text);
    if (newLength > width) {
        newLength = width;
    }
    const size_t count = oldLength > newLength ? oldLength : newLength;
    const bool colorChanged = field.color != color || field.background != background || field.size != size;

    display.setTextSize(size);
    display.setTextColor(color, background);
    for (size_t i = 0; i < count; ++i) {
        const char next = i < newLength ? text[i] : ' ';
        if (colorChanged || i >= oldLength || next != field.text[i]) {
            display.setCursor(x + i * DISPLAY_CHARACTER_WIDTH * size, y);
            display.write(static_cast<uint8_t>(next));
        }
    }
    memcpy(field.text, text, newLength);
    field.text[newLength] = '\0';
    field.color = color;
    field.background = background;
    field.size = size;
}

/**
 * @brief A vételi ikonokat vagy aktív adáskor a piros DCF-feliratot rajzolja.
 *
 * A vételi ikonokat csak az első híváskor, saját állapotváltozáskor vagy
 * adásból vételbe váltáskor frissíti, így a kijelzőforgalom alacsony marad.
 * @param carrier Igaz, ha a vevő vivőt észlel.
 * @param synchronized Igaz, ha friss, megerősített szinkron áll rendelkezésre.
 * @param dcfTransmitting Igaz, ha éppen folyamatban van a DCF-adás.
 */
void drawReceptionIcons(bool carrier, bool synchronized, bool dcfTransmitting) {
    constexpr uint8_t SYNC_ICON_CENTER_X = 75U;    // A szinkronóra középpontjának vízszintes helye.
    constexpr uint8_t SYNC_ICON_CLEAR_OFFSET = 6U; // A törlési terület bal széle ennyivel van a középponttól.
    static const uint8_t antennaPresent[] PROGMEM = {0x48, 0x12, 0x91, 0x89, 0xA3, 0xC5, 0xA1, 0x85, 0x91, 0x89, 0x49, 0x92, 0x03, 0xC0};
    static const uint8_t antennaAbsent[] PROGMEM = {0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x00, 0x80, 0x00, 0x80, 0x00, 0x80, 0x03, 0xC0};
    static bool initialized = false;
    static bool previousCarrier = false;
    static bool previousSync = false;
    static bool previousTransmitting = false;
    const bool modeChanged = !initialized || dcfTransmitting != previousTransmitting;

    if (modeChanged) {
        display.fillRect(34, 0, 58, 17, ST77XX_BLACK);
    }
    if (dcfTransmitting) {

        // "DCF ADAS" felirat rajzolása piros színnel
        if (modeChanged) {
            display.setTextSize(1);
            display.setTextColor(ST77XX_RED, ST77XX_BLACK);
            display.setCursor(39, 6);
            display.print("DCF ADAS");
        }
    } else {

        // Carrier ikon rajzolása
        if (modeChanged || carrier != previousCarrier) {
            display.drawBitmap(42, 6, carrier ? antennaPresent : antennaAbsent, 16, 7, carrier ? ST77XX_GREEN : ST77XX_YELLOW, ST77XX_BLACK);
        }

        // Szinkron (óra) ikon rajzolása
        if (modeChanged || synchronized != previousSync) {
            display.fillRect(SYNC_ICON_CENTER_X - SYNC_ICON_CLEAR_OFFSET, 2, 13, 13, ST77XX_BLACK);
            const uint16_t color = synchronized ? ST77XX_GREEN : ST77XX_YELLOW;
            display.drawCircle(SYNC_ICON_CENTER_X, 8, 5, color);

            // Óra ikon belső mutatók rajzolása szinkron esetén
            if (synchronized) {
                display.drawFastVLine(SYNC_ICON_CENTER_X, 5, 4, color);
                display.drawFastHLine(SYNC_ICON_CENTER_X, 8, 3, color);
            }
        }
    }
    previousCarrier = carrier;
    previousSync = synchronized;
    previousTransmitting = dcfTransmitting;
    initialized = true;
}

/**
 * @brief Splash képernyő rajzolása.
 *
 * A vevő és a keverő a másik core-on indul
 *
 * @param receiverReady Igaz, ha a vevő mintavételezése sikeresen elindult.
 */
void drawStartupSplash(bool receiverReady) {
    display.setTextSize(1);
    display.setTextColor(ST77XX_CYAN, ST77XX_BLACK);
    display.setCursor(22, 6);
    display.print("PICO  |  RADIO");

    display.drawCircle(14, 36, 7, ST77XX_BLUE);
    display.drawCircle(14, 36, 3, ST77XX_CYAN);
    display.fillCircle(14, 36, 1, ST77XX_WHITE);
    display.drawCircle(114, 36, 7, ST77XX_BLUE);
    display.drawCircle(114, 36, 3, ST77XX_CYAN);
    display.fillCircle(114, 36, 1, ST77XX_WHITE);

    display.setTextSize(2);
    display.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
    display.setCursor(34, 27);
    display.print("HGA22");
    display.setTextSize(1);
    display.setTextColor(ST77XX_CYAN, ST77XX_BLACK);
    display.setCursor(28, 51);
    display.print("DCF77 BRIDGE");
    display.setTextColor(receiverReady ? ST77XX_GREEN : ST77XX_RED, ST77XX_BLACK);
    display.setCursor(receiverReady ? 34 : 37, 69);
    display.print(receiverReady ? "VEVO AKTIV" : "VEVO HIBA");

    display.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
    display.setCursor(22, 92);
    display.print("LONGWAVE CLOCK");
    display.setTextColor(ST77XX_YELLOW, ST77XX_BLACK);
    display.setCursor(19, 108);
    display.print("DCF: NINCS ADAS");
}

/**
 * @brief A megnyomás élét pergésmentesítve érzékeli.
 * @param pin A belső felhúzással és földre kapcsoló gombbal használt GPIO.
 * @return Igaz egyszer, egy legalább 30 ms-ig stabil lenyomás után.
 */
bool buttonPressed(uint8_t pin) {

    /**
     * @brief Egyetlen gomb nyers és pergésmentesített állapota.
     */
    struct ButtonState {
        bool raw = false;
        bool stable = false;
        uint32_t changed = 0;
    };
    static ButtonState buttons[BUTTON_COUNT];

    // A tömb sorrendje: menü, következő, kiválasztás.
    const uint8_t index = pin == BoardPins::BUTTON_MENU ? 0 : pin == BoardPins::BUTTON_NEXT ? 1 : 2;
    ButtonState &button = buttons[index];
    const bool pressed = digitalRead(pin) == LOW;
    const uint32_t now = millis();
    if (pressed != button.raw) {
        button.raw = pressed;
        button.changed = now;
    }
    if (button.raw != button.stable && now - button.changed >= BUTTON_DEBOUNCE_MS) {
        button.stable = button.raw;
        return button.stable;
    }
    return false;
}

/**
 * @brief A kijelzőmezők gyorsítótára és az 1. mag menüjének állapota.
 */
struct UiContext {
    DisplayField title, hoursMinutes, seconds, date;
    DisplayField status, snr, gain, supply, dcf;
    DisplayField menuRows[MENU_VISIBLE_ITEMS];
    bool menuRowSelected[MENU_VISIBLE_ITEMS] = {};
    bool menuOpen = false;
    uint8_t menuItem = 0;
    uint8_t menuFirstVisible = 0;
};

/**
 * @brief Törli a menü és az állapotnézet közös területét és mezőinek gyorsítótárát.
 * @param[in,out] ui A kijelzőmezők és a menü aktuális állapota.
 */
void clearMenuArea(UiContext &ui) {
    display.fillRect(0, MENU_AREA_Y, DISPLAY_WIDTH, DISPLAY_HEIGHT - MENU_AREA_Y, ST77XX_BLACK);
    ui.dcf = DisplayField{};
    for (uint8_t row = 0; row < MENU_VISIBLE_ITEMS; ++row) {
        ui.menuRows[row] = DisplayField{};
        ui.menuRowSelected[row] = false;
    }
}

/**
 * @brief Pergésmentesített gombnyomások alapján kezeli a menüt és küldi a parancsokat.
 * @param[in,out] ui A menü kiválasztását és a törlendő kijelzőmezőket tartalmazó állapot.
 */
void processButtons(UiContext &ui) {

    // Menü gomb kezelése
    if (buttonPressed(BoardPins::BUTTON_MENU)) {
        ui.menuOpen = !ui.menuOpen;
        clearMenuArea(ui);
    }

    // Következő gomb kezelése
    if (buttonPressed(BoardPins::BUTTON_NEXT) && ui.menuOpen) {
        ui.menuItem = (ui.menuItem + 1U) % MENU_ITEM_COUNT;
    }

    // Kiválasztás/OK gomb kezelése
    if (buttonPressed(BoardPins::BUTTON_SELECT) && ui.menuOpen) {
        switch (ui.menuItem) {
            case MENU_AGC:
                sendMenuCommand(MenuCommand::AGC);
                break;
            case MENU_DCF:
                sendMenuCommand(MenuCommand::DCF);
                break;
            case MENU_INTERVAL:
                sendMenuCommand(MenuCommand::INTERVAL);
                break;
            case MENU_CLEAR_TUNING:
                sendMenuCommand(MenuCommand::CLEAR_TUNING);
                break;
            case MENU_EXIT:
                ui.menuOpen = false;
                clearMenuArea(ui);
                break;
        }
    }
}

/**
 * @brief Megjeleníti a fejlécet, a vételi vagy adási jelzést és a tápfeszültséget.
 * @param[in,out] ui A fejléc mezőinek korábbi tartalma.
 * @param state A vevőmag által közzétett állapot pillanatképe.
 */
void drawHeader(UiContext &ui, const DisplayState &state) {

    char text[24];

    // Fejléc rajzolása
    drawField(ui.title, 4, 6, 1, ST77XX_CYAN, "HGA22");

    // Vételi ikonok rajzolása
    drawReceptionIcons(state.carrier, state.synchronized, state.dcfStatus.state == Dcf77State::TRANSMITTING);

    // Tápfeszültség rajzolása jobbra igazítva
    if (state.supplyValid) {
        snprintf(text, sizeof(text), "%lu.%02luV", static_cast<unsigned long>(state.supplyMv / 1000U), static_cast<unsigned long>((state.supplyMv % 1000U) / 10U));
        char alignedVoltage[7];
        snprintf(alignedVoltage, sizeof(alignedVoltage), "%6s", text);
        drawField(ui.supply, 92, 6, 1, ST77XX_WHITE, alignedVoltage);
    } else {
        // Tápfeszültség érvénytelen, hibajelzés vagy figyelmeztetés megjelenítése
        drawField(ui.supply, 92, 6, 1, state.supplyAttempted ? ST77XX_RED : ST77XX_YELLOW, state.supplyAttempted ? "V:HIBA" : "V:--");
    }
}

/**
 * @brief Megjeleníti az időt, a dátumot és az esetleges hiba- vagy mentési jelzést.
 * @param[in,out] ui Az óra és az állapotjelzés mezőinek korábbi tartalma.
 * @param state A vevőmag által közzétett idő- és hibaállapot.
 */
void drawClock(UiContext &ui, const DisplayState &state) {
    char text[24];
    const uint16_t timeColor = state.synchronized ? ST77XX_GREEN : ST77XX_YELLOW;

    // Idő és dátum rajzolása
    if (state.timeValid) {
        snprintf(text, sizeof(text), "%02u:%02u", static_cast<unsigned>(state.time.hour), static_cast<unsigned>(state.time.minute));
        drawField(ui.hoursMinutes, 4, 26, 3, timeColor, text);
        snprintf(text, sizeof(text), "%02u", static_cast<unsigned>(state.time.second));
        drawField(ui.seconds, 99, 34, 2, timeColor, text);
        const char *weekday = state.time.weekday >= 1 && state.time.weekday <= 7 ? WEEKDAYS[state.time.weekday - 1U] : "--";
        snprintf(text, sizeof(text), "%04u-%02u-%02u %*s", static_cast<unsigned>(state.time.year), static_cast<unsigned>(state.time.month), static_cast<unsigned>(state.time.day), static_cast<int>(WEEKDAY_FIELD_WIDTH),
                 weekday);
    } else {
        drawField(ui.hoursMinutes, 4, 26, 3, ST77XX_YELLOW, "--:--");
        drawField(ui.seconds, 99, 34, 2, ST77XX_YELLOW, "--");
        snprintf(text, sizeof(text), "---- -- -- %*s", static_cast<int>(WEEKDAY_FIELD_WIDTH), "--");
    }
    drawField(ui.date, DATE_ROW_X, DATE_ROW_Y, 1, ST77XX_WHITE, text);

    const bool receiverError = state.samplingInitialized && !state.samplingReady;
    const char *statusText = receiverError ? "VEVO HIBA" : state.settingsError ? "BEALL HIBA" : state.calibrationError ? "KAL HIBA" : state.settingsPending ? "MENTES FUGG" : "";
    const uint16_t statusColor = !receiverError && !state.settingsError && !state.calibrationError && state.settingsPending ? ST77XX_YELLOW : ST77XX_RED;
    drawField(ui.status, 28, STATUS_ROW_Y, 1, statusColor, statusText);
}

/**
 * @brief Kirajzolja az AGC-fokozatot és a becsült jel–zaj arányt.
 * @param[in,out] ui A mérési mezők korábbi tartalma.
 * @param state A vétel megjelenítendő pillanatképe.
 */
void drawReceiverMeasurements(UiContext &ui, const DisplayState &state) {
    char text[24];

    // AGC rajzolása
    if (state.agcEnabled) {
        snprintf(text, sizeof(text), "AGC:%u", static_cast<unsigned>(state.gain));
    } else {
        snprintf(text, sizeof(text), "AGC:OFF");
    }
    drawField(ui.gain, 4, MEASUREMENTS_ROW_Y, 1, ST77XX_WHITE, text);

    // SNR rajzolása
    if (state.snrValid) {
        snprintf(text, sizeof(text), "SNR:%+ddB", static_cast<int>(state.snrDb));
    } else {
        snprintf(text, sizeof(text), "SNR:--");
    }
    drawField(ui.snr, 60, MEASUREMENTS_ROW_Y, 1, ST77XX_WHITE, text);
}

/**
 * @brief Összeállítja egy menüpont aktuális feliratát.
 * @param item A megjelenítendő menüpont sorszáma.
 * @param state A megjelenítendő beállítások pillanatképe.
 * @param[out] text A nullával lezárt felirat célterülete.
 * @param textSize A célterület mérete bájtban.
 */
void formatMenuItem(uint8_t item, const DisplayState &state, char *text, size_t textSize) {
    switch (item) {
        case MENU_AGC:
            snprintf(text, textSize, "AGC: %s", state.agcEnabled ? "BE" : "KI");
            break;
        case MENU_DCF:
            snprintf(text, textSize, "DCF: %s", state.dcfError ? "HIBA" : state.dcfEnabled ? "BE" : "KI");
            break;
        case MENU_INTERVAL:
            snprintf(text, textSize, "DCF IDOKOZ: %u perc", static_cast<unsigned>(state.dcfInterval));
            break;
        case MENU_CLEAR_TUNING:
#if HGA_TUNING_EEPROM_ENABLED && HGA_AUTO_TUNE_ENABLED
            snprintf(text, textSize, "%s", state.tuningClearPending ? "TORLES FOLYAMATBAN" : "HANGOLAS TORLESE");
#else
            snprintf(text, textSize, "NEM ELERHETO");
#endif
            break;
        case MENU_EXIT:
            snprintf(text, textSize, "KILEPES");
            break;
    }
}

/**
 * @brief Kirajzolja a görgethető menüt, inverz színnel jelölve a kiválasztott sort.
 * @param[in,out] ui A menü kiválasztása, görgetési helye és a sorok korábbi tartalma.
 * @param state A megjelenítendő beállítások pillanatképe.
 */
void drawMenu(UiContext &ui, const DisplayState &state) {
    if (ui.menuItem < ui.menuFirstVisible) {
        ui.menuFirstVisible = ui.menuItem;
    } else if (ui.menuItem >= ui.menuFirstVisible + MENU_VISIBLE_ITEMS) {
        ui.menuFirstVisible = ui.menuItem - MENU_VISIBLE_ITEMS + 1U;
    }

    for (uint8_t row = 0; row < MENU_VISIBLE_ITEMS; ++row) {
        const uint8_t item = ui.menuFirstVisible + row;
        const uint8_t y = MENU_ROW_Y + row * MENU_ROW_HEIGHT;
        const bool selected = item == ui.menuItem;
        const uint16_t background = selected ? ST77XX_WHITE : ST77XX_BLACK;
        if (selected != ui.menuRowSelected[row]) {
            display.fillRect(MENU_ROW_X, y, DISPLAY_WIDTH - 2U * MENU_ROW_X, DISPLAY_CHARACTER_HEIGHT, background);
            ui.menuRows[row] = DisplayField{};
            ui.menuRowSelected[row] = selected;
        }
        char text[24] = {};
        if (item < MENU_ITEM_COUNT) {
            formatMenuItem(item, state, text, sizeof(text));
        }
        drawField(ui.menuRows[row], MENU_ROW_X, y, 1, selected ? ST77XX_BLACK : ST77XX_WHITE, text, background);
    }
}

/**
 * @brief Kirajzolja a DCF-adás állapotát a menü helyén.
 * @param[in,out] ui Az állapotmező korábbi tartalma.
 * @param state Az adás megjelenítendő pillanatképe.
 */
void drawReceiverStatus(UiContext &ui, const DisplayState &state) {

    char text[24];

    if (state.dcfStatus.state == Dcf77State::STARTING) {
        snprintf(text, sizeof(text), "DCF: INDULASRA VAR");

    } else if (state.dcfStatus.state == Dcf77State::TRANSMITTING) {
        snprintf(text, sizeof(text), "DCF ADAS %u:%02u", static_cast<unsigned>(state.dcfProgress / Dcf77Schedule::SECONDS_PER_MINUTE), static_cast<unsigned>(state.dcfProgress % Dcf77Schedule::SECONDS_PER_MINUTE));

    } else if (state.dcfStatus.state == Dcf77State::INTERVAL) {
        snprintf(text, sizeof(text), "DCF: IDOKOZ %" PRIu32 ":%02" PRIu32, state.dcfStatus.remainingSeconds / Dcf77Schedule::SECONDS_PER_MINUTE, state.dcfStatus.remainingSeconds % Dcf77Schedule::SECONDS_PER_MINUTE);

    } else {
        snprintf(text, sizeof(text), "DCF: %s", dcf77StateName(state.dcfStatus.state));
    }

    drawField(ui.dcf, 4, 119, 1, state.dcfStatus.state == Dcf77State::ERROR ? ST77XX_RED : ST77XX_CYAN, text);
}
} // namespace

/**
 * @brief A core-1-en inicializálja a megadott SPI-lábakra kötött kijelzőt.
 *
 * Az indítóképernyő a vevő inicializálása után öt másodpercig látható, miközben
 * a másik core folytatja a vételt.
 */
void setup1() {

    while (!displayStateReady()) {
        delay(1);
    }

    // Gombok inicializálása
    pinMode(BoardPins::BUTTON_MENU, INPUT_PULLUP);
    pinMode(BoardPins::BUTTON_NEXT, INPUT_PULLUP);
    pinMode(BoardPins::BUTTON_SELECT, INPUT_PULLUP);

    // SPI lábak beállítása a kijelzőhöz
    SPI.setSCK(BoardPins::DISPLAY_SCK);
    SPI.setTX(BoardPins::DISPLAY_MOSI);
    SPI.begin();

    // Kijelző inicializálása
    display.initR(INITR_144GREENTAB);
    display.setRotation(0);
    display.fillScreen(ST77XX_BLACK);
    display.setTextWrap(false);
    display.drawFastHLine(4, 20, 120, ST77XX_CYAN);
    display.drawFastHLine(4, 84, 120, ST77XX_CYAN);

    DisplayState state;
    do {
        state = readDisplayState();
        if (!state.samplingInitialized) {
            delay(1);
        }
    } while (!state.samplingInitialized);

    // Várakozás a mintavétel inicializálására
    drawStartupSplash(state.samplingReady);

    delay(5000); // Öt másodpercig látható az indítóképernyő

    // Indítóképernyő törlése
    display.fillRect(22, 6, 84, 8, ST77XX_BLACK);
    display.fillRect(7, 27, 115, 18, ST77XX_BLACK);
    display.fillRect(28, 51, 72, 8, ST77XX_BLACK);
    display.fillRect(34, 69, 60, 8, ST77XX_BLACK);
    display.fillRect(22, 92, 84, 8, ST77XX_BLACK);
    display.fillRect(19, 108, 90, 8, ST77XX_BLACK);
}

/**
 * @brief A core-1-en futó ciklus: kezeli a gombokat és frissíti a kijelzőt.
 */
void loop1() {
    static UiContext ui;

    // Gombok feldolgozása és kijelző frissítése
    processButtons(ui);

    // Kijelző frissítése a jelenlegi állapot alapján
    const DisplayState state = readDisplayState();
    drawHeader(ui, state);
    drawClock(ui, state);
    drawReceiverMeasurements(ui, state);

    // Menü megjelenítése, ha aktív, különben a vevő állapotának rajzolása
    if (ui.menuOpen) {
        drawMenu(ui, state);
    } else {
        drawReceiverStatus(ui, state);
    }

    // A loop késleltetése a felhasználói felület frissítési gyakoriságának szabályozásához
    delay(UI_LOOP_DELAY_MS);
}
