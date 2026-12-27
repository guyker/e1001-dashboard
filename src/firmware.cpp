#include <Arduino.h>
#include <SPI.h>
#include <gdey/GxEPD2_750_GDEY075T7.h>

#include "dashboard.hpp"

namespace {

constexpr int kEpdClock = 7;
constexpr int kEpdMosi = 9;
constexpr int kEpdCs = 10;
constexpr int kEpdDc = 11;
constexpr int kEpdReset = 12;
constexpr int kEpdBusy = 13;
constexpr int kSdCs = 14;

static_assert(dashboard::kWidth == GxEPD2_750_GDEY075T7::WIDTH &&
              dashboard::kHeight == GxEPD2_750_GDEY075T7::HEIGHT,
              "The dashboard must match the panel geometry");

SPIClass panel_bus(HSPI);
GxEPD2_750_GDEY075T7 panel(kEpdCs, kEpdDc, kEpdReset, kEpdBusy);
dashboard::Frame frame;

}  // namespace

void setup() {
    Serial.begin(115200);
    Serial.println("E1001 dashboard: rendering the offline sample");

    // The unused microSD slot shares the panel's SPI bus.
    pinMode(kSdCs, OUTPUT);
    digitalWrite(kSdCs, HIGH);
    panel_bus.begin(kEpdClock, -1, kEpdMosi, -1);
    panel.selectSPI(panel_bus, SPISettings(2000000, MSBFIRST, SPI_MODE0));
    panel.init(0);

    dashboard::render(dashboard::kSampleData, frame);
    // The controller takes 0 for black; the shared frame uses 1.
    panel.writeImageForFullRefresh(frame.data(), 0, 0, dashboard::kWidth, dashboard::kHeight, true);
    panel.refresh(false);
    panel.hibernate();
    Serial.println("E1001 dashboard: refresh cycle finished; panel hibernating");
}

void loop() {
    delay(1000);
}
