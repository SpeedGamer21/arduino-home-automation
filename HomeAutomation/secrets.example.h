// Copy this file to secrets.h and fill in the values from your Blynk console.
// secrets.h is listed in .gitignore so your token never gets committed.
#define BLYNK_TEMPLATE_ID "TMPLxxxxxxxx"
#define BLYNK_TEMPLATE_NAME "YourTemplateName"
#define BLYNK_AUTH_TOKEN "YourAuthToken"

// Shared key for local control from the web app (no spaces, up to 32 characters).
// Set the same value as DEVICE_KEY for the web app on the NAS.
#define LOCAL_CONTROL_KEY "change-me-to-a-random-string"

// Wake-on-LAN target: MAC address of the PC's wired network adapter.
// e.g. 1C:69:7A:12:34:56 -> { 0x1C, 0x69, 0x7A, 0x12, 0x34, 0x56 }
// All zeros = not set up (wake requests are logged but nothing is sent).
#define WOL_MAC { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 }
