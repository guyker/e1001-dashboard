#include <Arduino.h>
#include <SPI.h>
#include <gdey/GxEPD2_750_GDEY075T7.h>

#include "dashboard.hpp"

namespace {

constexpr int epdClock = 7;
constexpr int epdMosi = 9;
constexpr int epdCs = 10;
constexpr int epdDc = 11;
constexpr int epdReset = 12;
constexpr int epdBusy = 13;
constexpr int sdCs = 14;

static_assert(dashboard::width == GxEPD2_750_GDEY075T7::WIDTH &&
              dashboard::height == GxEPD2_750_GDEY075T7::HEIGHT,
              "The dashboard must match the panel geometry");

SPIClass panelBus(HSPI);
GxEPD2_750_GDEY075T7 panel(epdCs, epdDc, epdReset, epdBusy);
dashboard::Frame frame;

}  // namespace

void setup() {
    Serial.begin(115200);
    Serial.println("E1001 dashboard: rendering the offline sample");

    // The unused microSD slot shares the panel's SPI bus.
    pinMode(sdCs, OUTPUT);
    digitalWrite(sdCs, HIGH);
    panelBus.begin(epdClock, -1, epdMosi, -1);
    panel.selectSPI(panelBus, SPISettings(2000000, MSBFIRST, SPI_MODE0));
    panel.init(0);

    dashboard::render(dashboard::sampleData, frame);
    // The controller takes 0 for black; the shared frame uses 1.
    panel.writeImageForFullRefresh(frame.data(), 0, 0, dashboard::width, dashboard::height, true);
    panel.refresh(false);
    panel.hibernate();
    Serial.println("E1001 dashboard: refresh cycle finished; panel hibernating");
}

void loop() {
    delay(1000);
}
