// Blynk credentials live in secrets.h (not committed). Copy secrets.example.h
// to secrets.h and fill in your own values.
#include "secrets.h"
#define BLYNK_PRINT Serial

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define TEMP_S V15
#define HUM_S  V16
#define DHTPIN 6
#define DHTTYPE DHT11

// Network mode
// 0 = DHCP (router assigns the IP). An Ethernet re-init can block up to
//     dhcpTimeout (10 s) while the router itself is down, freezing local controls.
// 1 = Static IP (recommended). Ethernet.begin() returns immediately, so local
//     controls never freeze. Set the addresses below first.
#define USE_STATIC_IP 0

#include <EthernetENC.h>  // ENC28J60 (the stack BlynkSimpleEthernetENC.h is built on)
#include <BlynkSimpleEthernetENC.h>
#include <DHT.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <TimeLib.h>
#include <IRremote.hpp>  // IRremote 4.x

#if USE_STATIC_IP
IPAddress staticIP(192, 168, 1, 50);     // pick an address outside the router's DHCP pool
IPAddress dnsIP(192, 168, 1, 1);
IPAddress gatewayIP(192, 168, 1, 1);
IPAddress subnetMask(255, 255, 255, 0);
#endif

// Event log -> NAS (runs nas_logger.py, which writes one .txt file per day)
IPAddress nasIP(10, 1, 0, 211);   // your NAS address 
const unsigned int logPort = 5140;  // UDP port, same on both sides

// Local control: the web app on the NAS sends commands to logPort on this
// controller, so the relays work from the web page even when Blynk or the
// internet is down. Requests must carry LOCAL_CONTROL_KEY from secrets.h.
#ifndef LOCAL_CONTROL_KEY
#error "Add #define LOCAL_CONTROL_KEY \"...\" to secrets.h (see secrets.example.h)"
#endif

// Wake-on-LAN: a magic packet broadcast on the LAN wakes the PC whose MAC is
// WOL_MAC in secrets.h. Triggered from Blynk (V8), the IR remote or the web app.
#ifndef WOL_MAC
#error "Add #define WOL_MAC { 0x.., ... } to secrets.h (see secrets.example.h)"
#endif
const byte wolMac[6] = WOL_MAC;
IPAddress wolBroadcast(255, 255, 255, 255);  // limited broadcast: needs no ARP, never leaves the LAN
const unsigned int wolPort = 9;
const unsigned long wolRepeatGuard = 2000;   // IR repeats / double taps send one packet
unsigned long lastWolTime = 0;

// Relay pins
const int relayPins[]  = {23, 25, 27, 29, 37, 35, 33, 31};
const int switchPins[] = {44, 42, 40, 38, 36, 34, 32, 30};

const int irReceiverPin = 2;
const int numMomentaryRelays = 4;
const int numPowerRelays = 4;
const int totalRelays = 8;

// IR codes (NEC, IRremote 4.x decodedRawData), one per relay
const unsigned long irCodes[] = {
  0xBF40FF00,  // relay 1 (push)
  0xBC43FF00,  // relay 2 (push)
  0xF807FF00,  // relay 3 (push)
  0xEA15FF00,  // relay 4 (push)
  0xBA45FF00,  // relay 5
  0xB946FF00,  // relay 6
  0xB847FF00,  // relay 7
  0xBB44FF00   // relay 8
};
const unsigned long irAllPowerCode = 0xE916FF00;  // relays 5-8 all on, or all off if all are on
const unsigned long irScreenCode = 0xE31CFF00;    // OLED sleep / wake
const unsigned long irWakeCode = 0xF609FF00;      // Wake-on-LAN
// Reserved, not used yet: 0xE619FF00, 0xF20DFF00, 0xE718FF00,
// 0xAD52FF00, 0xF708FF00, 0xA55AFF00

DHT dht(DHTPIN, DHTTYPE);

#define OLED_RESET 4
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// Your logo bitmap stays unchanged
static const unsigned char PROGMEM image_data_LOGOarray[] = {
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x7f, 0xfe, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0xff, 0xff, 0xe0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0f, 0xff, 0xff, 0xf0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1f, 0xff, 0xff, 0xfc, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x7f, 0xff, 0xff, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xff, 0xff, 0xff, 0xff, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0xff, 0xff, 0xff, 0xff, 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x03, 0xff, 0xff, 0xff, 0xe7, 0xe0, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x07, 0xff, 0xff, 0xff, 0xc7, 0xf0, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x0f, 0xff, 0xff, 0xff, 0x07, 0xf8, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x1f, 0xff, 0xff, 0xf0, 0x07, 0xfc, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x1f, 0xff, 0xf4, 0x00, 0x0f, 0xfc, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x3f, 0xff, 0x00, 0x00, 0x0f, 0xfe, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x7f, 0xf8, 0x00, 0x00, 0x1f, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x7f, 0xe0, 0x00, 0x00, 0x1f, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0xff, 0xc0, 0x00, 0x00, 0x3f, 0xff, 0x80, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0xff, 0x80, 0x00, 0x00, 0xff, 0xff, 0x80, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0xfe, 0x17, 0x80, 0x4b, 0xff, 0xff, 0x80, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x01, 0xfe, 0x7f, 0x81, 0xff, 0xff, 0xff, 0xc0, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x01, 0xf8, 0xff, 0x01, 0xff, 0xff, 0xff, 0xc0, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x01, 0xf9, 0xff, 0x01, 0xff, 0xff, 0xff, 0xc0, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x01, 0xf1, 0xff, 0x03, 0xff, 0x8e, 0xff, 0xc0, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x01, 0xf3, 0xff, 0x03, 0xff, 0x06, 0x7f, 0xc0, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x03, 0xe3, 0xfe, 0x07, 0xff, 0x00, 0x7f, 0xc0, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x01, 0xe3, 0xfe, 0x07, 0xff, 0x00, 0x7f, 0xe0, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x03, 0xe3, 0xfe, 0x0f, 0xff, 0x80, 0xff, 0xc0, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x01, 0xe3, 0xfc, 0x0f, 0x07, 0xc3, 0xff, 0xe0, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x03, 0xe1, 0xfc, 0x0e, 0x03, 0xc3, 0xff, 0xc0, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x01, 0xe0, 0xfc, 0x1e, 0x03, 0xc1, 0xff, 0xc0, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x01, 0xe0, 0x3c, 0x1c, 0x03, 0xc3, 0xff, 0xc0, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x01, 0xe0, 0x7c, 0x1c, 0x63, 0xc3, 0xff, 0xc0, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x01, 0xf0, 0xf8, 0x1c, 0x63, 0xc3, 0xff, 0xc0, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x01, 0xfb, 0xfc, 0x1c, 0x63, 0xc3, 0xff, 0xc0, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0xff, 0xf8, 0x3c, 0x43, 0xc7, 0xff, 0x80, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0xff, 0xfc, 0x1c, 0x47, 0x87, 0xff, 0x80, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0xff, 0xfc, 0x1c, 0x07, 0x0f, 0xff, 0x80, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x7f, 0xfc, 0x1e, 0x0f, 0x0f, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x7f, 0xfe, 0x0e, 0x1c, 0x1f, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x3f, 0xfe, 0x04, 0x00, 0x3f, 0xfe, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x3f, 0xff, 0x00, 0x00, 0x3f, 0xfe, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x1f, 0xff, 0x81, 0xe0, 0xff, 0xfc, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x0f, 0xff, 0xff, 0xff, 0xff, 0xf8, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x07, 0xff, 0xff, 0xff, 0xff, 0xf0, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x07, 0xff, 0xff, 0xff, 0xff, 0xf0, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0xff, 0xff, 0xff, 0xff, 0xe0, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xff, 0xff, 0xff, 0xff, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x7f, 0xff, 0xff, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x3f, 0xff, 0xff, 0xfe, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0f, 0xff, 0xff, 0xf8, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x03, 0xff, 0xff, 0xe0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x7f, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0x50, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

byte mac[] = { 0xDE, 0xAD, 0xBE, 0xEF, 0xFE, 0xED };
char auth[] = BLYNK_AUTH_TOKEN;

// Debounce
const unsigned long debounceTime = 200;   // repeat guard for IR / Blynk triggers
const unsigned long switchDebounce = 50;  // contact bounce filter for wall switches
unsigned long lastPressTime[8] = {0};

// Wall switch edge detection (power relays toggle once per press, not while held)
int switchRaw[8];
int switchStable[8];
unsigned long switchChangeTime[8] = {0};

// Momentary relay state
bool momentaryActive[4] = {false, false, false, false};
unsigned long momentaryStart[4] = {0, 0, 0, 0};
const unsigned long momentaryDuration = 1000;

// Power relay changed locally (IR / wall switch) while offline -> push to app on reconnect
bool pendingAppUpdate[4] = {false, false, false, false};

// Reconnect control (interval grows while offline so blocking attempts happen less often)
unsigned long lastReconnectAttempt = 0;
unsigned long reconnectInterval = 5000;
const unsigned long reconnectIntervalMin = 5000;
const unsigned long reconnectIntervalMax = 30000;
uint8_t reconnectFailures = 0;
const uint8_t failuresBeforeEthernetReset = 6;
const unsigned long dhcpTimeout = 10000;      // library default is 60 s
const uint16_t blynkConnectTimeout = 3000;    // TCP connect, library default is 5 s

// Display timing (redraw only when something changed)
unsigned long lastDisplayUpdate = 0;
const unsigned long displayMinGap = 200;   // never redraw faster than this
bool displayDirty = true;

// Rotating pages: network -> temperature -> humidity
enum DisplayPage : uint8_t { PAGE_NETWORK, PAGE_TEMP, PAGE_HUMIDITY, PAGE_COUNT };
uint8_t currentPage = PAGE_NETWORK;
uint8_t previousPage = PAGE_NETWORK;
unsigned long lastPageChange = 0;
const unsigned long pageInterval = 4000;

// Animations (non-blocking, one frame per loop pass at most; a full frame
// takes ~25 ms on 400 kHz I2C, so the loop still runs between frames)
unsigned long pageEnterTime = 0;
bool sliding = false;                       // new page slides in, old one out
bool wasAnimating = false;
const unsigned long slideDuration = 350;
const unsigned long growDuration = 700;     // gauges / thermometer fill up
const unsigned long noticePopIn = 200;      // pop-up frame zooms open
const unsigned long animFrameGap = 35;      // ~25 fps while sliding / filling
const unsigned long noticeFrameGap = 100;   // pop-up: rays pulse, time bar shrinks
const unsigned long scanFrameGap = 250;     // offline: signal bar sweep

// Relay pop-up (shown over the pages when a relay changes)
enum NoticeKind : uint8_t { NOTICE_PULSE, NOTICE_ON, NOTICE_OFF, NOTICE_WAKE, NOTICE_WAKE_FAILED };
bool noticeActive = false;
unsigned long noticeStart = 0;
const unsigned long noticeDuration = 3000;
uint8_t noticeRelay = 0;
uint8_t noticeKind = NOTICE_ON;
uint8_t noticeSource = 0;
bool lastShownOnline = false;
bool screenOn = true;               // toggled from the IR remote
unsigned long lastIrActionTime = 0;  // repeat guard for the all-relays / screen buttons

// Sensor timing / cached readings
unsigned long lastSensorRead = 0;
const unsigned long sensorInterval = 10000;
float temperature = NAN;
float humidity = NAN;

// Online / offline tracking for the log
bool everOnline = false;
unsigned long offlineSince = 0;

// ------------------------
// Event log
// ------------------------
// Events are queued in RAM and sent one at a time to the NAS, which acks each
// one. Unacked events are resent, so events that happen while the LAN or the
// ENC28J60 is down still arrive (with their original time) once it's back.
enum EventType : uint8_t { EV_BOOT, EV_ONLINE, EV_OFFLINE, EV_ETH_REINIT, EV_MOMENTARY, EV_POWER, EV_DROPPED, EV_WOL };
enum EventSource : uint8_t { SRC_APP, SRC_IR, SRC_SWITCH, SRC_WEB };

struct LogEvent {
  uint32_t ms;     // millis() when it happened
  uint32_t value;
  uint16_t seq;
  uint8_t type;
  uint8_t a;
  uint8_t b;
};

EthernetUDP logUdp;
const uint8_t logQueueSize = 24;
LogEvent logQueue[logQueueSize];
uint8_t logHead = 0;
uint8_t logCount = 0;
uint16_t logSeq = 0;
uint16_t bootId = 0;           // lets the NAS tell reboots apart
uint32_t logDropped = 0;
bool logAwaitingAck = false;
unsigned long lastLogSend = 0;
const unsigned long logRetryInterval = 2000;
unsigned long lastHeartbeat = 0;
const unsigned long heartbeatInterval = 60000;
uint16_t lastControlId = 0;  // a resent web command is answered again but not re-run

// ------------------------
// Relay helpers
// ------------------------
bool isRelayOn(int relayIndex) {
  return digitalRead(relayPins[relayIndex]) == LOW; // active LOW
}

void triggerMomentaryRelay(int relayIndex, uint8_t source) {
  unsigned long currentMillis = millis();

  if (currentMillis - lastPressTime[relayIndex] >= debounceTime) {
    lastPressTime[relayIndex] = currentMillis;

    // Log once per pulse, not on every re-trigger while a button is held
    if (!momentaryActive[relayIndex]) logEvent(EV_MOMENTARY, relayIndex, source, 0);

    bool wasActive = momentaryActive[relayIndex];
    digitalWrite(relayPins[relayIndex], LOW);  // ON (active LOW)
    momentaryStart[relayIndex] = currentMillis;
    momentaryActive[relayIndex] = true;
    if (!wasActive) showRelayNotice(relayIndex, NOTICE_PULSE, source);
  }
}

void updateMomentaryRelays() {
  unsigned long currentMillis = millis();

  for (int i = 0; i < numMomentaryRelays; i++) {
    if (momentaryActive[i] && (currentMillis - momentaryStart[i] >= momentaryDuration)) {
      digitalWrite(relayPins[i], HIGH);  // OFF
      momentaryActive[i] = false;
      if (noticeActive) displayDirty = true;  // refresh the relay strip in the pop-up
    }
  }
}

// Keep the app button in step with a local change, or remember it for the next reconnect
void reportPowerRelay(int relayIndex) {
  int i = relayIndex - numMomentaryRelays;

  if (Blynk.connected()) {
    Blynk.virtualWrite(V4 + i, isRelayOn(relayIndex) ? 1 : 0);
    pendingAppUpdate[i] = false;
  } else {
    pendingAppUpdate[i] = true;
  }
}

void togglePowerRelay(int relayIndex, uint8_t source) {
  digitalWrite(relayPins[relayIndex], isRelayOn(relayIndex) ? HIGH : LOW);
  reportPowerRelay(relayIndex);
  logEvent(EV_POWER, relayIndex, source, isRelayOn(relayIndex));
  showRelayNotice(relayIndex, isRelayOn(relayIndex) ? NOTICE_ON : NOTICE_OFF, source);
}

void setPowerRelayFromApp(int i, int value) {
  int relayIndex = i + numMomentaryRelays;
  bool on = value != 0;

  // Only log real changes (syncVirtual on every reconnect re-sends the same state)
  bool changed = on != isRelayOn(relayIndex);
  if (changed) logEvent(EV_POWER, relayIndex, SRC_APP, on);

  digitalWrite(relayPins[relayIndex], on ? LOW : HIGH);
  pendingAppUpdate[i] = false;
  if (changed) showRelayNotice(relayIndex, on ? NOTICE_ON : NOTICE_OFF, SRC_APP);
}

void setPowerRelay(int relayIndex, bool on, uint8_t source) {
  if (on != isRelayOn(relayIndex)) togglePowerRelay(relayIndex, source);
}

// Push relays are left alone so this never opens the gate / garage
void toggleAllPowerRelays(uint8_t source) {
  bool allOn = true;
  for (int i = numMomentaryRelays; i < totalRelays; i++) {
    if (!isRelayOn(i)) allOn = false;
  }
  for (int i = numMomentaryRelays; i < totalRelays; i++) {
    setPowerRelay(i, !allOn, source);
  }
}

void toggleScreen() {
  screenOn = !screenOn;
  display.ssd1306_command(screenOn ? SSD1306_DISPLAYON : SSD1306_DISPLAYOFF);
  if (screenOn) displayDirty = true;  // redraw with current values
}

// Magic packet: 6 x 0xFF, then the target MAC 16 times. Shares logUdp because
// EthernetENC has only 2 UDP sockets; the web app's reply address is kept apart.
// Returns false if WOL_MAC is still the all-zero placeholder or the send failed.
bool sendWakeOnLan(uint8_t source) {
  unsigned long now = millis();
  if (lastWolTime && now - lastWolTime < wolRepeatGuard) return true;  // already sent
  lastWolTime = now;

  bool macSet = false;
  for (uint8_t i = 0; i < 6; i++) {
    if (wolMac[i]) macSet = true;
  }

  bool ok = false;
  if (macSet && logUdp.beginPacket(wolBroadcast, wolPort)) {
    for (uint8_t i = 0; i < 6; i++) logUdp.write((uint8_t)0xFF);
    for (uint8_t i = 0; i < 16; i++) logUdp.write(wolMac, 6);
    ok = logUdp.endPacket();
  }

  Serial.println(ok ? F("Wake-on-LAN packet sent") : F("Wake-on-LAN not sent"));
  logEvent(EV_WOL, ok, source, macSet);
  showRelayNotice(0, ok ? NOTICE_WAKE : NOTICE_WAKE_FAILED, source);
  return ok;
}

// ------------------------
// Blynk handlers
// ------------------------
BLYNK_WRITE(V0) { if (param.asInt()) triggerMomentaryRelay(0, SRC_APP); }
BLYNK_WRITE(V1) { if (param.asInt()) triggerMomentaryRelay(1, SRC_APP); }
BLYNK_WRITE(V2) { if (param.asInt()) triggerMomentaryRelay(2, SRC_APP); }
BLYNK_WRITE(V3) { if (param.asInt()) triggerMomentaryRelay(3, SRC_APP); }

BLYNK_WRITE(V4) { setPowerRelayFromApp(0, param.asInt()); }
BLYNK_WRITE(V5) { setPowerRelayFromApp(1, param.asInt()); }
BLYNK_WRITE(V6) { setPowerRelayFromApp(2, param.asInt()); }
BLYNK_WRITE(V7) { setPowerRelayFromApp(3, param.asInt()); }

BLYNK_WRITE(V8) { if (param.asInt()) sendWakeOnLan(SRC_APP); }  // Wake-on-LAN

BLYNK_CONNECTED() {
  for (int i = 0; i < numPowerRelays; i++) {
    if (pendingAppUpdate[i]) {
      // Changed locally while offline: local state wins, push it to the app
      Blynk.virtualWrite(V4 + i, isRelayOn(i + numMomentaryRelays) ? 1 : 0);
      pendingAppUpdate[i] = false;
    } else {
      // No local change: restore the state stored in the app
      Blynk.syncVirtual(V4 + i);
    }
  }
}

// ------------------------
// Inputs
// ------------------------
void checkManualSwitches() {
  unsigned long now = millis();

  for (int i = 0; i < totalRelays; i++) {
    int raw = digitalRead(switchPins[i]);

    if (raw != switchRaw[i]) {
      switchRaw[i] = raw;
      switchChangeTime[i] = now;
    }

    if (now - switchChangeTime[i] >= switchDebounce && raw != switchStable[i]) {
      switchStable[i] = raw;

      // Power relays toggle once per press
      if (raw == LOW && i >= numMomentaryRelays) {
        togglePowerRelay(i, SRC_SWITCH);
      }
    }

    // Momentary relays stay energised while the button is held (same as before)
    if (i < numMomentaryRelays && switchStable[i] == LOW) {
      triggerMomentaryRelay(i, SRC_SWITCH);
    }
  }
}

void checkIRRemote() {
  if (IrReceiver.decode()) {
    unsigned long receivedCode = IrReceiver.decodedIRData.decodedRawData;
    IrReceiver.resume();

    for (int i = 0; i < numMomentaryRelays; i++) {
      if (receivedCode == irCodes[i]) {
        Serial.println(F("IR triggered momentary relay"));
        triggerMomentaryRelay(i, SRC_IR);
        return;
      }
    }

    for (int i = 0; i < numPowerRelays; i++) {
      int relayIndex = i + numMomentaryRelays;

      if (receivedCode == irCodes[relayIndex]) {
        Serial.println(F("IR toggled power relay"));

        unsigned long currentMillis = millis();
        if (currentMillis - lastPressTime[relayIndex] >= debounceTime) {
          lastPressTime[relayIndex] = currentMillis;
          togglePowerRelay(relayIndex, SRC_IR);
        }
        return;
      }
    }

    if (receivedCode == irWakeCode) {
      sendWakeOnLan(SRC_IR);  // has its own repeat guard
      return;
    }

    if (receivedCode == irAllPowerCode || receivedCode == irScreenCode) {
      unsigned long currentMillis = millis();
      if (currentMillis - lastIrActionTime < debounceTime) return;
      lastIrActionTime = currentMillis;

      if (receivedCode == irAllPowerCode) {
        Serial.println(F("IR toggled all power relays"));
        toggleAllPowerRelays(SRC_IR);
      } else {
        Serial.println(F("IR toggled screen"));
        toggleScreen();
      }
    }
  }
}

// ------------------------
// Blynk / Ethernet
// ------------------------
bool startEthernet() {
  logUdp.stop();

#if USE_STATIC_IP
  Ethernet.begin(mac, staticIP, dnsIP, gatewayIP, subnetMask);  // returns immediately
  bool ok = true;
#else
  bool ok = Ethernet.begin(mac, dhcpTimeout) != 0;  // DHCP, blocks until a lease or timeout
#endif

  logUdp.begin(logPort);  // re-init wipes the UDP socket, so reopen it
  return ok;
}

void tryBlynkReconnect() {
  unsigned long now = millis();

  if (now - lastReconnectAttempt < reconnectInterval) return;

  Serial.println(F("Trying Blynk reconnect..."));
  Blynk.disconnect();  // stop the old client so UIPEthernet frees its socket

  if (Blynk.connect(300)) {
    Serial.println(F("Blynk reconnected"));
    reconnectFailures = 0;
    reconnectInterval = reconnectIntervalMin;
  } else {
    reconnectFailures++;
    if (reconnectInterval < reconnectIntervalMax) reconnectInterval += 5000;

    // Re-init the ENC28J60 only after repeated failures (recovers a locked-up
    // chip, or picks up a new lease after a router reboot)
    if (reconnectFailures >= failuresBeforeEthernetReset) {
      reconnectFailures = 0;
      Serial.println(F("Re-initialising Ethernet..."));
      Blynk.disconnect();
      bool ok = startEthernet();
      if (!ok) Serial.println(F("DHCP failed"));
      logEvent(EV_ETH_REINIT, ok, 0, failuresBeforeEthernetReset);
      displayDirty = true;
    }
  }

  // Measure the interval from the end of the attempt, since connecting can block
  lastReconnectAttempt = millis();
}

// ------------------------
// Event log
// ------------------------
void logEvent(uint8_t type, uint8_t a, uint8_t b, uint32_t value) {
  if (logCount == logQueueSize) {  // full: drop the oldest
    logHead = (logHead + 1) % logQueueSize;
    logCount--;
    logDropped++;
    logAwaitingAck = false;
  }

  LogEvent &e = logQueue[(logHead + logCount) % logQueueSize];
  e.ms = millis();
  e.value = value;
  e.seq = ++logSeq;
  if (e.seq == 0) e.seq = ++logSeq;  // 0 is reserved for heartbeats
  e.type = type;
  e.a = a;
  e.b = b;
  logCount++;
}

void printSource(uint8_t source) {
  if (source == SRC_APP) logUdp.print(F("app"));
  else if (source == SRC_IR) logUdp.print(F("IR remote"));
  else if (source == SRC_SWITCH) logUdp.print(F("wall switch"));
  else logUdp.print(F("web app"));
}

void printEvent(const LogEvent &e) {
  switch (e.type) {
    case EV_BOOT:
      logUdp.print(F("Controller started"));
      if (!e.a) logUdp.print(F(" (DHCP failed, running offline)"));
      break;
    case EV_ONLINE:
      logUdp.print(F("Blynk ONLINE"));
      if (e.value) {
        logUdp.print(F(" (was offline "));
        logUdp.print(e.value);
        logUdp.print(F(" s)"));
      }
      break;
    case EV_OFFLINE:
      logUdp.print(F("Blynk OFFLINE (internet or Blynk server unreachable)"));
      break;
    case EV_ETH_REINIT:
      logUdp.print(F("Ethernet module re-initialised after "));
      logUdp.print(e.value);
      logUdp.print(F(" failed reconnects"));
      if (!e.a) logUdp.print(F(", DHCP FAILED"));
      break;
    case EV_MOMENTARY:
      logUdp.print(F("Relay "));
      logUdp.print(e.a + 1);
      logUdp.print(F(" pulsed by "));
      printSource(e.b);
      break;
    case EV_POWER:
      logUdp.print(F("Relay "));
      logUdp.print(e.a + 1);
      logUdp.print(e.value ? F(" switched ON by ") : F(" switched OFF by "));
      printSource(e.b);
      break;
    case EV_DROPPED:
      logUdp.print(e.value);
      logUdp.print(F(" events lost (log queue full while NAS unreachable)"));
      break;
    case EV_WOL:
      if (e.a) logUdp.print(F("Wake-on-LAN sent by "));
      else if (!e.value) logUdp.print(F("Wake-on-LAN not sent (set WOL_MAC in secrets.h), asked by "));
      else logUdp.print(F("Wake-on-LAN FAILED (network busy), asked by "));
      printSource(e.b);
      break;
  }
}

// Local control request from the web app (shares the log socket: EthernetENC
// has only 2 UDP sockets and DNS / DHCP need the other one)
//   "C <key> <id> S"                 status only
//   "C <key> <id> P <relay 1-4>"     pulse a momentary relay
//   "C <key> <id> W <relay 5-8> <0|1>"  switch a power relay
//   "C <key> <id> L"                 send the Wake-on-LAN packet
// Reply: "R <id> <OK|ERR> <relay bits> <blynk 0|1> <uptime s> <temp> <hum>"
void handleControl(char *msg) {
  char *key = strtok(msg + 2, " ");
  char *idText = strtok(NULL, " ");
  char *cmd = strtok(NULL, " ");
  char *relayText = strtok(NULL, " ");
  char *valueText = strtok(NULL, " ");
  if (!key || !idText || !cmd || strcmp(key, LOCAL_CONTROL_KEY) != 0) return;  // ignore silently

  uint16_t id = strtoul(idText, NULL, 10);
  int relay = relayText ? atoi(relayText) : 0;
  bool isNew = id != lastControlId;  // the web app resends with the same id if a reply is lost
  bool ok = true;

  if (*cmd == 'P' && relay >= 1 && relay <= numMomentaryRelays) {
    if (isNew) triggerMomentaryRelay(relay - 1, SRC_WEB);
  } else if (*cmd == 'W' && relay > numMomentaryRelays && relay <= totalRelays && valueText) {
    if (isNew) setPowerRelay(relay - 1, atoi(valueText) != 0, SRC_WEB);
  } else if (*cmd == 'L') {
    if (isNew) ok = sendWakeOnLan(SRC_WEB);
  } else if (*cmd != 'S') {
    ok = false;
  }
  if (*cmd != 'S') lastControlId = id;

  uint8_t relayBits = 0;
  for (int i = 0; i < totalRelays; i++) {
    if (isRelayOn(i)) relayBits |= 1 << i;
  }

  if (logUdp.beginPacket(logUdp.remoteIP(), logUdp.remotePort())) {
    logUdp.print(F("R "));
    logUdp.print(id);
    logUdp.print(ok ? F(" OK ") : F(" ERR "));
    logUdp.print(relayBits);
    logUdp.print(Blynk.connected() ? F(" 1 ") : F(" 0 "));
    logUdp.print(millis() / 1000);
    logUdp.print(' ');
    logUdp.print(temperature, 1);  // "nan" until the first good reading
    logUdp.print(' ');
    logUdp.print(humidity, 1);
    logUdp.endPacket();
  }
}

// Non-blocking: handles at most two incoming packets and one send per call
void processLog() {
  // Acks from the NAS ("ACK <bootId> <seq>") and web app requests ("C ...").
  // The library buffers up to 2 incoming packets.
  for (uint8_t i = 0; i < 2 && logUdp.parsePacket() > 0; i++) {
    char buf[64];
    int n = logUdp.read((unsigned char*)buf, sizeof(buf) - 1);
    buf[n > 0 ? n : 0] = 0;
    logUdp.discardReceived();

    unsigned int ackBoot, ackSeq;
    if (buf[0] == 'C' && buf[1] == ' ') {
      handleControl(buf);
    } else if (sscanf(buf, "ACK %u %u", &ackBoot, &ackSeq) == 2 &&
        logCount > 0 && ackBoot == bootId && ackSeq == logQueue[logHead].seq) {
      logHead = (logHead + 1) % logQueueSize;
      logCount--;
      logAwaitingAck = false;
    }
  }

  if (logDropped && logCount < logQueueSize) {
    uint32_t dropped = logDropped;
    logDropped = 0;
    logEvent(EV_DROPPED, 0, 0, dropped);
  }

  unsigned long now = millis();

  if (logCount > 0) {
    if (logAwaitingAck && now - lastLogSend < logRetryInterval) return;

    // "<bootId> <seq> <age ms> <text>" - the NAS subtracts the age to get the real time
    const LogEvent &e = logQueue[logHead];
    if (logUdp.beginPacket(nasIP, logPort)) {
      logUdp.print(bootId);
      logUdp.print(' ');
      logUdp.print(e.seq);
      logUdp.print(' ');
      logUdp.print(now - e.ms);
      logUdp.print(' ');
      printEvent(e);
      logUdp.endPacket();
    }
    lastLogSend = now;
    logAwaitingAck = true;
  } else if (now - lastHeartbeat >= heartbeatInterval) {
    // Heartbeat (seq 0, not written to the file) lets the NAS notice silent gaps
    lastHeartbeat = now;
    if (logUdp.beginPacket(nasIP, logPort)) {
      logUdp.print(bootId);
      logUdp.print(F(" 0 0 HB"));
      logUdp.endPacket();
    }
  }
}

// ------------------------
// Sensors / Display
// ------------------------
void readSensor() {
  // One real DHT read per call: readTemperature() reuses the reading
  // readHumidity() just took (library caches it for 2 s)
  float h = dht.readHumidity();
  float t = dht.readTemperature();

  if (isnan(h) || isnan(t)) {
    Serial.println(F("Failed to read from DHT sensor!"));
    return;
  }

  if (h != humidity || t != temperature) {
    humidity = h;
    temperature = t;
    displayDirty = true;
  }

  if (Blynk.connected()) {
    Blynk.virtualWrite(TEMP_S, t);
    Blynk.virtualWrite(HUM_S, h);
  }
}

// Pop up "RELAY n ON/OFF/PULSE" over the rotating pages for a few seconds
void showRelayNotice(uint8_t relayIndex, uint8_t kind, uint8_t source) {
  noticeRelay = relayIndex;
  noticeKind = kind;
  noticeSource = source;
  noticeStart = millis();
  noticeActive = true;
  displayDirty = true;
}

// 0..1 progress of an animation that started at 'start'
float animProgress(unsigned long start, unsigned long duration) {
  unsigned long t = millis() - start;
  if (t >= duration) return 1.0;
  return (float)t / duration;
}

// Fast start, soft landing
float easeOut(float p) {
  float q = 1.0 - p;
  return 1.0 - q * q * q;
}

// Inverted title bar with page dots on the right
void drawHeader() {
  display.fillRoundRect(0, 0, 128, 12, 3, WHITE);
  display.setTextSize(1);
  display.setTextColor(BLACK);
  display.setCursor(4, 2);
  if (currentPage == PAGE_NETWORK) display.print(F("NETWORK"));
  else if (currentPage == PAGE_TEMP) display.print(F("TEMPERATURE"));
  else display.print(F("HUMIDITY"));

  for (uint8_t i = 0; i < PAGE_COUNT; i++) {
    int x = 106 + i * 8;
    if (i == currentPage) display.fillCircle(x, 5, 2, BLACK);
    else display.drawCircle(x, 5, 2, BLACK);
  }
  display.setTextColor(WHITE);
}

// Big reading with a unit after it ("%" or a degree sign + "C")
void drawBigValue(float value, bool isTemp, int ox) {
  char buf[8];
  if (isnan(value)) strcpy(buf, "--");
  else dtostrf(value, 0, 1, buf);

  display.setTextSize(3);
  display.setCursor(ox + 30, 16);
  display.print(buf);

  int x = ox + 30 + strlen(buf) * 18 + 2;
  display.setTextSize(2);
  if (isTemp) {
    display.drawCircle(x + 2, 18, 2, WHITE);
    display.setCursor(x + 6, 16);
    display.print('C');
  } else {
    display.setCursor(x, 16);
    display.print('%');
  }
}

// Status word under the reading plus a level bar that fills up (grow 0..1)
void drawGauge(const __FlashStringHelper *label, float value, float maxValue, int ox, float grow) {
  display.setTextSize(1);
  display.setCursor(ox + 30, 43);
  display.print(label);

  display.drawRoundRect(ox + 30, 54, 96, 9, 2, WHITE);
  if (!isnan(value)) {
    int w = constrain((int)(value / maxValue * 92 * grow), 0, 92);
    if (w > 0) display.fillRect(ox + 32, 56, w, 5, WHITE);
  }
}

void drawNetworkContent(int ox, float grow) {
  bool online = Blynk.connected();
  unsigned long now = millis();

  // Signal bars: build up one by one when online, a single bar sweeps while offline
  uint8_t litBars = (uint8_t)ceil(grow * 4);
  uint8_t scan = (now / 250) % 4;
  for (uint8_t i = 0; i < 4; i++) {
    int h = 6 + i * 5;
    int x = ox + 4 + i * 7;
    bool filled = online ? i < litBars : i == scan;
    if (filled) display.fillRect(x, 38 - h, 5, h, WHITE);
    else display.drawRect(x, 38 - h, 5, h, WHITE);
  }

  display.setTextSize(2);
  display.setCursor(ox + 36, 16);
  display.print(online ? F("ONLINE") : F("OFFLINE"));
  display.setTextSize(1);
  display.setCursor(ox + 36, 33);
  if (online) {
    display.print(F("Blynk connected"));
  } else {
    display.print(F("Reconnecting"));
    for (uint8_t i = 0; i < (now / 400) % 4; i++) display.print('.');
  }

  for (int x = 0; x < 128; x += 3) display.drawPixel(ox + x, 43, WHITE);

  display.setCursor(ox, 46);
  display.print(F("IP  "));
  display.print(Ethernet.localIP());
  display.setCursor(ox, 56);
  display.print(F("DNS "));
  display.print(Ethernet.dnsServerIP());
}

void drawTempContent(int ox, float grow) {
  // Thermometer, its liquid rising to the current reading (0-50 C, the DHT11 range)
  display.drawRoundRect(ox + 9, 15, 9, 36, 4, WHITE);
  display.fillCircle(ox + 13, 54, 7, WHITE);
  if (!isnan(temperature)) {
    int level = constrain((int)(temperature / 50.0 * 30 * grow), 0, 30);
    display.fillRect(ox + 11, 49 - level, 5, level + 1, WHITE);
  }
  for (int y = 20; y <= 44; y += 6) display.drawFastHLine(ox + 19, y, 3, WHITE);  // scale ticks

  drawBigValue(temperature, true, ox);

  const __FlashStringHelper *label;
  if (isnan(temperature)) label = F("NO READING");
  else if (temperature < 18) label = F("COLD");
  else if (temperature <= 27) label = F("COMFORTABLE");
  else if (temperature <= 32) label = F("WARM");
  else label = F("HOT");
  drawGauge(label, temperature, 50, ox, grow);
}

void drawHumidityContent(int ox, float grow) {
  // Water drop with a curved shine
  display.fillTriangle(ox + 13, 18, ox + 4, 44, ox + 22, 44, WHITE);
  display.fillCircle(ox + 13, 47, 9, WHITE);
  display.drawCircleHelper(ox + 13, 47, 6, 8, BLACK);

  drawBigValue(humidity, false, ox);

  const __FlashStringHelper *label;
  if (isnan(humidity)) label = F("NO READING");
  else if (humidity < 30) label = F("DRY");
  else if (humidity <= 60) label = F("COMFORTABLE");
  else label = F("HUMID");
  drawGauge(label, humidity, 100, ox, grow);
}

// Page body (everything below the title bar), shifted right by ox pixels
void drawPageContent(uint8_t page, int ox, float grow) {
  if (page == PAGE_NETWORK) drawNetworkContent(ox, grow);
  else if (page == PAGE_TEMP) drawTempContent(ox, grow);
  else drawHumidityContent(ox, grow);
}

void drawRelayNotice() {
  unsigned long t = millis() - noticeStart;

  // Pop-in: the frame zooms out from the centre before the content appears
  if (t < noticePopIn) {
    float e = easeOut((float)t / noticePopIn);
    int w = 16 + (int)(112 * e);
    int h = 8 + (int)(56 * e);
    display.drawRoundRect(64 - w / 2, 32 - h / 2, w, h, 5, WHITE);
    return;
  }

  display.drawRoundRect(0, 0, 128, 64, 5, WHITE);

  // Time-left bar along the top edge
  unsigned long left = t < noticeDuration ? noticeDuration - t : 0;
  display.drawFastHLine(6, 2, (int)(116UL * left / noticeDuration), WHITE);

  bool wake = noticeKind == NOTICE_WAKE || noticeKind == NOTICE_WAKE_FAILED;
  bool on = noticeKind != NOTICE_OFF && noticeKind != NOTICE_WAKE_FAILED;
  bool lit = on;
  if (noticeKind == NOTICE_PULSE || noticeKind == NOTICE_WAKE) lit = (t / 250) % 2 == 0;  // bulb flashes

  // Light bulb: solid with pulsing rays when on, hollow when off
  int cx = 20, cy = 20;
  if (lit) {
    int ray = (t / 300) % 2 == 0 ? 3 : 1;  // rays grow and shrink
    display.fillCircle(cx, cy, 9, WHITE);
    display.drawLine(cx, cy - 12, cx, cy - 12 - ray, WHITE);
    display.drawLine(cx - 12, cy, cx - 12 - ray, cy, WHITE);
    display.drawLine(cx + 12, cy, cx + 12 + ray, cy, WHITE);
    display.drawLine(cx - 9, cy - 9, cx - 9 - ray + 1, cy - 9 - ray + 1, WHITE);
    display.drawLine(cx + 9, cy - 9, cx + 9 + ray - 1, cy - 9 - ray + 1, WHITE);
  } else {
    display.drawCircle(cx, cy, 9, WHITE);
  }
  display.fillRect(cx - 4, cy + 10, 9, 2, WHITE);
  display.fillRect(cx - 3, cy + 13, 7, 2, WHITE);

  display.setTextSize(2);
  display.setTextColor(WHITE);
  display.setCursor(42, 5);
  if (wake) {
    display.print(F("WAKE PC"));
  } else {
    display.print(F("RELAY "));
    display.print(noticeRelay + 1);
  }

  // State in an inverted pill for ON / PULSE / SENT, outlined for OFF / FAIL
  const __FlashStringHelper *state;
  int len;
  if (noticeKind == NOTICE_WAKE) { state = F("SENT"); len = 4; }
  else if (noticeKind == NOTICE_WAKE_FAILED) { state = F("FAIL"); len = 4; }
  else if (noticeKind == NOTICE_PULSE) { state = F("PULSE"); len = 5; }
  else if (on) { state = F("ON"); len = 2; }
  else { state = F("OFF"); len = 3; }
  int w = len * 12 + 8;
  if (on) {
    display.fillRoundRect(42, 23, w, 19, 4, WHITE);
    display.setTextColor(BLACK);
  } else {
    display.drawRoundRect(42, 23, w, 19, 4, WHITE);
  }
  display.setCursor(46, 25);
  display.print(state);
  display.setTextColor(WHITE);

  // Source of the change
  display.setTextSize(1);
  display.setCursor(6, 44);
  display.print(F("by "));
  if (noticeSource == SRC_APP) display.print(F("Blynk app"));
  else if (noticeSource == SRC_IR) display.print(F("IR remote"));
  else if (noticeSource == SRC_SWITCH) display.print(F("wall switch"));
  else display.print(F("web app"));

  // All 8 relays at a glance (filled = on), the changed one underlined
  for (int i = 0; i < totalRelays; i++) {
    int x = 8 + i * 14;
    if (isRelayOn(i)) display.fillRect(x, 54, 10, 6, WHITE);
    else display.drawRect(x, 54, 10, 6, WHITE);
    if (i == noticeRelay && !wake) display.drawFastHLine(x, 61, 10, WHITE);
  }
}

void lcdText() {
  display.clearDisplay();
  display.setTextColor(WHITE);

  if (noticeActive) {
    drawRelayNotice();
  } else {
    float grow = easeOut(animProgress(pageEnterTime, growDuration));
    int ox = 0;
    if (sliding) ox = (int)(128 * (1.0 - easeOut(animProgress(pageEnterTime, slideDuration))));

    // Old page slides out to the left while the new one slides in from the right
    if (ox > 0) drawPageContent(previousPage, ox - 128, 1.0);
    drawPageContent(currentPage, ox, grow);
    drawHeader();  // title bar stays put on top
  }

  display.display();
}

// Rotates the pages, runs the animations and expires the relay pop-up.
// Draws at most one frame per call so the switches / IR / Blynk keep running.
void updateDisplay() {
  unsigned long now = millis();

  if (noticeActive) {
    if (now - noticeStart >= noticeDuration) {
      noticeActive = false;
      lastPageChange = now;  // give the current page its full time again
      pageEnterTime = now;   // replay the gauge fill (no slide)
      sliding = false;
      displayDirty = true;
    }
  } else if (now - lastPageChange >= pageInterval) {
    previousPage = currentPage;
    currentPage = (currentPage + 1) % PAGE_COUNT;
    lastPageChange = now;
    pageEnterTime = now;
    sliding = true;
    displayDirty = true;
  }

  // Frame rate: fast while something moves, otherwise redraw only on a change
  unsigned long frameGap = 0;  // 0 = nothing animating
  if (noticeActive) frameGap = (now - noticeStart < noticePopIn) ? animFrameGap : noticeFrameGap;
  else if (now - pageEnterTime < growDuration) frameGap = animFrameGap;
  else if (currentPage == PAGE_NETWORK && !Blynk.connected()) frameGap = scanFrameGap;

  if (!frameGap && wasAnimating) displayDirty = true;  // draw the final resting frame
  wasAnimating = frameGap != 0;

  if (!screenOn) return;

  bool due = frameGap ? now - lastDisplayUpdate >= frameGap
                      : displayDirty && now - lastDisplayUpdate >= displayMinGap;
  if (due) {
    lastDisplayUpdate = now;
    displayDirty = false;
    lcdText();
  }
}

// ------------------------
// Setup / Loop
// ------------------------
void setup() {
  // Relays first so they are held OFF during the boot logo
  for (int i = 0; i < totalRelays; i++) {
    pinMode(relayPins[i], OUTPUT);
    digitalWrite(relayPins[i], HIGH); // OFF, active LOW
  }

  // Switch init
  for (int i = 0; i < totalRelays; i++) {
    pinMode(switchPins[i], INPUT_PULLUP);
    switchRaw[i] = digitalRead(switchPins[i]);
    switchStable[i] = switchRaw[i];
  }

  Serial.begin(9600);

  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println(F("SSD1306 allocation failed"));
    for (;;);
  }
  Wire.setClock(400000); // faster I2C so display refreshes block the loop less
  display.setTextWrap(false);  // sliding pages put text past the edge; clip it, don't wrap

  display.clearDisplay();
  display.drawBitmap(0, 0, image_data_LOGOarray, 128, 64, 1);
  display.display();
  delay(2000);

  dht.begin();
  IrReceiver.begin(irReceiverPin, DISABLE_LED_FEEDBACK);

  randomSeed(analogRead(A15) ^ micros());  // A15 left unconnected
  bootId = random(1, 65535);

  // Start Ethernet + Blynk config once (no Blynk.begin, so offline mode never blocks)
  bool ethernetOk = startEthernet();
  if (!ethernetOk) Serial.println(F("DHCP failed, running offline"));
  logEvent(EV_BOOT, ethernetOk, 0, 0);
  Blynk.config(auth);
  _blynkEthernetClient.setConnectionTimeout(blynkConnectTimeout);  // client object from BlynkSimpleEthernetENC.h
  Blynk.connect(1000); // one short startup attempt
  lastReconnectAttempt = millis();

  readSensor();

  // First page animates in right after the logo
  lastPageChange = millis();
  pageEnterTime = millis();
}

void loop() {
  // Local controls always work first
  checkManualSwitches();
  checkIRRemote();
  updateMomentaryRelays();

  // Keep network side lightweight
  if (Blynk.connected()) {
    Blynk.run();
    Ethernet.maintain();
  } else {
    tryBlynkReconnect();
  }

  bool online = Blynk.connected();
  if (online != lastShownOnline) {
    lastShownOnline = online;
    displayDirty = true;

    if (online) {
      logEvent(EV_ONLINE, 0, 0, everOnline ? (millis() - offlineSince) / 1000 : 0);
      everOnline = true;
    } else {
      offlineSince = millis();
      logEvent(EV_OFFLINE, 0, 0, 0);
    }
  }

  processLog();

  // DHT read briefly disables interrupts, which corrupts an IR frame being
  // received, so only read while the IR receiver is idle
  if (millis() - lastSensorRead >= sensorInterval && IrReceiver.isIdle()) {
    lastSensorRead = millis();
    readSensor();
  }

  // Rotating pages + relay pop-up, redrawn only when something changed
  updateDisplay();
}
