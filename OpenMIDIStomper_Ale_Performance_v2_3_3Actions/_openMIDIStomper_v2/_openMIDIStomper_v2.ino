#include "ButtonDefinitions.h"
#include "PerformanceConfig.h"
#include "LEDControl.h"
#include "MIDIOut.h"
#include "PerformanceEngine.h"
#include "ButtonLogic.h"
#include "MessageConfigurations.h"
#include "PotentiometerControl.h"

#include "usb_rename.h" // https://github.com/mon/Arduino-USB-Rename

// Product name, Manufacturer, serial
USBRename dummy = USBRename("StomperAYRES", "Alexandre Ayres", "0002");

void setup() {
  Serial.begin(115200);

  setupButtons();
  setupLEDs();
  initMessageArrays();
  configureMessages();
  initializePerformanceState();

  for (int i = 0; i < N_POTS; i++) {
    responsivePot[i] = ResponsiveAnalogRead(0, true, snapMultiplier);
    responsivePot[i].setAnalogResolution(1023);
  }
}

void loop() {
  scanButtonMatrix();
  performanceLoop();
  potentiometers();
}
