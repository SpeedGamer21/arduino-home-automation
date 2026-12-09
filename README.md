# Arduino Home Automation

An Arduino Mega controller for 8 relays. You can switch them from wall switches, an IR remote, the Blynk app, or a web page on your NAS. Local control keeps working when the internet or the network is down. Events are logged to a NAS as one text file per day.

## Features

- **8 relays (active LOW)**
  - Relays 1–4 are *momentary*. They pulse for 1 s, for things like gate or garage openers.
  - Relays 5–8 are *power* relays that toggle on and off.
- **Four ways to control them:** wall push buttons, an NEC IR remote, the Blynk app, and a web app on the NAS. The web app talks to the controller over the LAN, so it keeps working when the internet or Blynk is down.
- **Offline-first.** Switches and IR never wait on the network.
  - Blynk reconnects in the background, retrying less often the longer it's offline.
  - The ENC28J60 is re-initialised only after repeated failures.
- **State sync.** A relay toggled locally while offline is pushed to the app when Blynk reconnects, instead of the app switching it back.
- **DHT11 temperature and humidity** go to Blynk and to a 128×64 SSD1306 OLED. The OLED also shows Blynk status, the IP address and the DNS server.
- **Event log on a NAS** (optional). Events are sent over UDP to a small Python service that writes `YYYY-MM-DD.txt` files. Events that happen while the LAN is down are queued and delivered later with their original time.

## Hardware

Board: Arduino Mega 2560.

### Relays and wall switches

| Relay | Type | Output to relay board | Wall switch input |
|---|---|---|---|
| 1 | Push (1 s pulse) | 23 | 44 |
| 2 | Push (1 s pulse) | 25 | 42 |
| 3 | Push (1 s pulse) | 27 | 40 |
| 4 | Push (1 s pulse) | 29 | 38 |
| 5 | Power (on/off) | 37 | 36 |
| 6 | Power (on/off) | 35 | 34 |
| 7 | Power (on/off) | 33 | 32 |
| 8 | Power (on/off) | 31 | 30 |

- Relay outputs are active LOW (LOW = on) and are held off from power-up.
- Wall switches are push buttons wired between the pin and GND. The internal pull-up is used, so no resistor is needed.

### Other modules

| Part | Pin(s) | Notes |
|---|---|---|
| ENC28J60 Ethernet module | 50 (MISO), 51 (MOSI), 52 (SCK), 53 (CS) | Hardware SPI; CS is the EthernetENC default |
| IR receiver | 2 | Signal |
| DHT11 | 6 | Data |
| SSD1306 OLED (I²C, 0x3C) | 20 (SDA), 21 (SCL) | |
| OLED reset | 4 | Reserved by the display library even if the module has no reset pin |
| Random seed | A15 | Leave unconnected |
| USB serial | 0 (RX), 1 (TX) | Serial monitor, 9600 baud |

> Power the ENC28J60 from its own 3.3 V regulator, or use the 5 V version of the module. It draws around 150–180 mA. Running it from the Mega's 3.3 V pin can cause lockups that no code can recover from.

## Firmware setup

1. Install these libraries in the Arduino IDE:
   - EthernetENC (the ENC28J60 stack Blynk uses; UIPEthernet is not needed)
   - Blynk
   - DHT sensor library (Adafruit), plus Adafruit Unified Sensor
   - Adafruit GFX and Adafruit SSD1306
   - Time
   - IRremote (4.x)
2. Copy `HomeAutomation/secrets.example.h` to `HomeAutomation/secrets.h` and fill in your Blynk template ID, template name and auth token. If you use the web app, also set `LOCAL_CONTROL_KEY` to a random string (no spaces, up to 32 characters). `secrets.h` is git-ignored.
3. Near the top of `HomeAutomation.ino`, choose the network mode:
   - `USE_STATIC_IP 1` (recommended): set `staticIP`, `dnsIP`, `gatewayIP` and `subnetMask`. Use an address outside your router's DHCP pool. Re-initialising Ethernet never blocks in this mode.
   - `USE_STATIC_IP 0`: use DHCP. Re-initialising Ethernet can block for up to 10 s (`dhcpTimeout`) while the router itself is down. If you use the web app, reserve the controller's address in your router so it doesn't change.
4. Set `nasIP` to your NAS's address if you use the logger.
5. If your remote is different, replace the codes in `irCodes[]` (entries 0–7 map to relays 1–8), `irAllPowerCode` and `irScreenCode`. See the table below.

### IR remote

| Code | Action |
|---|---|
| `0xBA45FF00`, `0xB946FF00`, `0xB847FF00`, `0xBB44FF00` | Toggle relays 5, 6, 7, 8 |
| `0xBF40FF00`, `0xBC43FF00`, `0xF807FF00`, `0xEA15FF00` | Pulse push relays 1, 2, 3, 4 |
| `0xE916FF00` | Relays 5–8 all on, or all off if they're all on already. Push relays 1–4 are never triggered. |
| `0xE31CFF00` | Put the OLED screen to sleep, or wake it |
| `0xF609FF00` | Wake-on-LAN: wake the PC set in `WOL_MAC` |
| `0xE619FF00`, `0xF20DFF00`, `0xE718FF00`, `0xAD52FF00`, `0xF708FF00`, `0xA55AFF00` | Reserved, no action yet |

### Blynk virtual pins

| Pin | Function |
|---|---|
| V0–V3 | Pulse relays 1–4 (push button) |
| V4–V7 | Relays 5–8 on/off (switch) |
| V8 | Wake-on-LAN (push button; any non-zero value sends the packet) |
| V15 | Temperature (°C) |
| V16 | Humidity (%) |

### Wake-on-LAN

The controller can wake a PC on the same LAN by broadcasting a magic packet (UDP port 9 to 255.255.255.255). Set the PC's wired MAC address in `WOL_MAC` in `secrets.h`, e.g. `{ 0x1C, 0x69, 0x7A, 0x12, 0x34, 0x56 }`. While it is all zeros, wake requests are logged as "not sent". Trigger it from Blynk (V8, add it as an integer 0–1 datastream), the IR remote (`0xF609FF00`), or the **Wake** card on the web app. On the PC, enable Wake-on-LAN in the BIOS/UEFI and on the network adapter (Windows: Device Manager → adapter → Power Management and Advanced → "Wake on Magic Packet"), and turn off Fast Startup.

## NAS event logger

`nas-logger/nas_logger.py` uses only the Python 3 standard library.

- It listens on UDP port 5140 and acknowledges each event, so the Arduino can resend anything lost.
- It appends each event to a text file for that day.
- If the Arduino's 60-second heartbeat goes quiet for more than 3 minutes, it writes a line noting the gap.

Run it directly:

```sh
LOG_DIR=/volume1/homeauto-logs python3 nas_logger.py
```

Or run it with Docker Compose, from the `nas-logger` folder:

```sh
docker compose up -d
```

By default, log files go to `nas-logger/logs`. To store them somewhere else, create a `.env` file next to `docker-compose.yml` containing, for example, `LOG_PATH=/volume1/homeauto-logs`. View the live output with `docker compose logs -f`.

If the NAS has a firewall, allow UDP port 5140 from the controller.

Example log:

```
2026-10-22 22:10:56  Controller started
2026-10-22 22:11:40  Relay 5 switched ON by IR remote
2026-10-22 22:12:03  Relay 2 pulsed by app
2026-10-22 23:40:12  Blynk OFFLINE (internet or Blynk server unreachable)
2026-10-22 23:42:30  Ethernet module re-initialised after 6 failed reconnects
2026-10-22 23:55:01  Blynk ONLINE (was offline 889 s)
```

> The logger protocol has no authentication. Only expose it on a trusted LAN.

## Web app

| Login | Dashboard |
|---|---|
| ![Web app login page](docs/login.png) | ![Web app dashboard](docs/screenshot.png) |

*Screenshots with sample data.*

`nas-logger/web_app.py` (Python 3 standard library only) serves a web page on port 8080. When `WEB_USER` and `WEB_PASSWORD` are set, it asks you to sign in first and keeps you signed in for 30 days (restarting the app signs everyone out). After signing in there are two tabs:

- **Dashboard.** Shows the controller's connection to the local network and to Blynk, its uptime, the temperature and humidity, and the 8 relays. You can pulse relays 1–4 and switch relays 5–8 on or off. It also shows the latest log entries.
- **Logs.** Browse every logged event, either all days or one day at a time. Filter by type (relay, network, system), search the text (e.g. `IR remote` or `Relay 5`), and download a single day as `.txt` or all logs as a `.zip`.

The web app talks straight to the controller over the LAN, never through the Blynk servers, so you can still control everything when the internet or Blynk is down. Commands go over UDP to the controller's `logPort` (5140), the same socket the event log uses. Each command carries `LOCAL_CONTROL_KEY`, and the controller ignores anything without it. A lost packet is resent with the same request id, so a pulse never runs twice. Changes made from the web page are logged as `by web app` and are pushed to the Blynk app when it's connected.

Connection status on the dashboard:

| Indicator | Meaning |
|---|---|
| Local network: Online | The controller answered the web app over the LAN. |
| Local network: Unreachable | No answer after 3 tries. The controller is off or disconnected, `DEVICE_IP` is wrong, or `DEVICE_KEY` doesn't match `LOCAL_CONTROL_KEY`. |
| Blynk cloud: Connected / Offline | The controller's own connection to the Blynk server, as reported by the controller. |

It starts together with the logger when you run `docker compose up -d`. To configure it, copy `nas-logger/.env.example` to `nas-logger/.env` (next to `docker-compose.yml`, git-ignored) and fill it in. Compose reads `.env` automatically. The main settings are:

```sh
DEVICE_IP=192.168.1.50                  # the controller's address
DEVICE_KEY=same-as-LOCAL_CONTROL_KEY    # from secrets.h
WEB_USER=admin
WEB_PASSWORD=choose-a-strong-password
# RELAY_NAMES=Gate,Garage           # optional; relays show as Switch 1-8 by default
WEB_PORT=8080                           # optional, host port
```

Then open `http://<nas-ip>:8080`. Without `DEVICE_IP` the page shows the logs only.

> The page can open the gate and the garage. Always set `WEB_USER` and `WEB_PASSWORD`. The login and the LAN commands are not encrypted, so this is only suitable on a trusted LAN. For access from outside, use a VPN (e.g. WireGuard or Tailscale) or a reverse proxy with HTTPS. Don't forward the port directly.

To run it without Docker:

```sh
LOG_DIR=/volume1/homeauto-logs DEVICE_IP=192.168.1.50 DEVICE_KEY=... WEB_USER=admin WEB_PASSWORD=... python3 web_app.py
```
