// IR code capture utility
// Upload this, open the Serial Monitor at 115200 baud and press each remote
// button. The printed 0x... value can be pasted straight into irCodes[] in
// HomeAutomation.ino (it is the same decodedRawData value that sketch compares).

#include <IRremote.hpp>  // IRremote 4.x

const int irReceiverPin = 2;  // same pin as HomeAutomation.ino

int buttonCount = 0;

void setup() {
  Serial.begin(115200);
  IrReceiver.begin(irReceiverPin, ENABLE_LED_FEEDBACK);

  Serial.println(F("IR capture ready - press a button on the remote"));
  Serial.print(F("Receiver on pin "));
  Serial.println(irReceiverPin);
  Serial.println();
}

void loop() {
  if (!IrReceiver.decode()) return;

  IRData &data = IrReceiver.decodedIRData;

  // Holding a button sends repeat frames (raw data 0) - skip them
  if (data.flags & IRDATA_FLAGS_IS_REPEAT) {
    IrReceiver.resume();
    return;
  }

  if (data.protocol == UNKNOWN) {
    Serial.println(F("Unknown protocol (noise or unsupported remote) - try again"));
    IrReceiver.printIRResultRawFormatted(&Serial, true);  // raw timings for debugging
  } else {
    buttonCount++;
    Serial.print(F("#"));
    Serial.print(buttonCount);
    Serial.print(F("  Protocol: "));
    Serial.print(getProtocolString(data.protocol));
    Serial.print(F("  Address: 0x"));
    Serial.print(data.address, HEX);
    Serial.print(F("  Command: 0x"));
    Serial.println(data.command, HEX);

    Serial.print(F("    Code for irCodes[]:  0x"));
    Serial.print((unsigned long)data.decodedRawData, HEX);
    Serial.println(F(","));
  }

  Serial.println();
  IrReceiver.resume();
}
