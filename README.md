# ESP8266 Smart Switch Box (4-Channel)

A Wi-Fi switch box built on an ESP8266 that controls **4 relays** from:

- a **mobile web app** served by the board itself (no app install needed)
- **Google Home** voice commands (and Alexa), through **Sinric Pro**
- simple **HTTP links**, for automations and other apps

![Screens: Switches page, edit sheet, Device page](screens.png)

---

## Contents

1. [Features](#features)
2. [Hardware](#hardware)
3. [Wiring](#wiring)
4. [Software setup](#software-setup)
5. [Configuration](#configuration)
6. [First boot](#first-boot)
7. [Using the web app](#using-the-web-app)
8. [Google Home setup](#google-home-setup)
9. [HTTP API](#http-api)
10. [How it works](#how-it-works)
11. [Troubleshooting](#troubleshooting)
12. [Safety](#safety)
13. [Files](#files)

---

## Features

| Feature | Details |
|---|---|
| 4 relay channels | Tap to toggle, plus **All on** and **All off** |
| Mobile web app | Dark, phone-first design with two pages: **Switches** and **Device** |
| Rename and icons | Each switch gets a name and one of 8 icons, saved **on the board** so every phone shows the same thing |
| Live sync | Every phone, the web app and Google Home stay in step (the page refreshes every 2 s) |
| Google Home and Alexa | Voice control and state sync through Sinric Pro |
| Remembers states | Relay states, names and icons survive power cuts (EEPROM) |
| Hotspot fallback | If home Wi-Fi isn't available, the board starts its own hotspot and keeps retrying home Wi-Fi in the background |
| Auto-reconnect | Rejoins home Wi-Fi after a drop |
| Local address | `http://switchbox.local` (mDNS) or the board's IP address |
| No relay click at boot | Relays are held OFF until the saved state is restored |

---

## Hardware

| Part | Notes |
|---|---|
| ESP8266 board | NodeMCU 1.0 (ESP-12E) or Wemos/LOLIN D1 mini |
| 4-channel relay module | 5 V coil; most modules are **active-LOW** (the default here) |
| 5 V power supply | At least 1 A (the relays draw about 70–80 mA each when on) |
| Jumper wires and a closed box | See [Safety](#safety) |

---

## Wiring

| Relay module | ESP8266 pin label | GPIO |
|---|---|---|
| IN1 (Switch 1) | **D1** | GPIO5 |
| IN2 (Switch 2) | **D2** | GPIO4 |
| IN3 (Switch 3) | **D5** | GPIO14 |
| IN4 (Switch 4) | **D6** | GPIO12 |
| VCC | **5V / Vin** | – |
| GND | **GND** | – |

```
 ESP8266 (NodeMCU)              4-Channel Relay Module
 ┌──────────────┐               ┌───────────────────┐
 │           D1 ├──────────────►│ IN1               │
 │           D2 ├──────────────►│ IN2               │
 │           D5 ├──────────────►│ IN3               │
 │           D6 ├──────────────►│ IN4               │
 │       5V/Vin ├──────────────►│ VCC               │
 │          GND ├──────────────►│ GND               │
 └──────────────┘               └───────────────────┘
```

These pins don't affect how the ESP8266 starts up, so the board always boots normally.
The sketch uses the **GPIO numbers** (`5, 4, 14, 12`), so it compiles whichever ESP8266 board is selected in the IDE.

**Load side of each relay:** connect the device's live wire through **COM → NO** (Normally Open). The device is then off whenever the relay is off or the board has no power.

---

## Software setup

1. **Arduino IDE.** Install it from arduino.cc.
2. **ESP8266 board package**
   - *File → Preferences → Additional Boards Manager URLs:*
     `https://arduino.esp8266.com/stable/package_esp8266com_index.json`
   - *Tools → Board → Boards Manager*: search **esp8266** and install it.
3. **Libraries** (*Sketch → Include Library → Manage Libraries*)
   - **SinricPro** (it installs **WebSockets** and **ArduinoJson** automatically)
   - If you also have `SinricPro_Generic` installed, delete it to avoid the "multiple libraries" warning.
4. **Board settings** (*Tools*)
   - Board: **NodeMCU 1.0 (ESP-12E Module)** or **LOLIN(WEMOS) D1 R2 & mini**
   - If you use *Generic ESP8266 Module*, set **Flash Size: 4MB (FS:2MB OTA:~1019KB)**
   - Upload speed: 115200 (or 921600 if your cable is good)

---

## Configuration

Everything you need to change is at the top of `esp8266_switchbox.ino`:

```cpp
// Home Wi-Fi
const char* WIFI_SSID = "YOUR_WIFI_NAME";
const char* WIFI_PASS = "YOUR_WIFI_PASSWORD";

// Fallback hotspot
const char* AP_SSID  = "SwitchBox-Setup";
const char* AP_PASS  = "12345678";          // min 8 characters
const char* HOSTNAME = "switchbox";         // -> http://switchbox.local

// Google Home via Sinric Pro (leave "YOUR_..." to disable)
const char* SINRIC_APP_KEY    = "YOUR_APP_KEY";
const char* SINRIC_APP_SECRET = "YOUR_APP_SECRET";
const char* SINRIC_DEVICE_IDS[4] = { "", "", "", "" };  // "" = local-only switch

// Relay pins (GPIO numbers) and logic
const uint8_t RELAY_PINS[4] = { 5, 4, 14, 12 };   // D1, D2, D5, D6
const bool RELAY_ACTIVE_LOW = true;               // false for active-HIGH modules
```

| Setting | When to change it |
|---|---|
| `WIFI_SSID` / `WIFI_PASS` | Always: your home Wi-Fi |
| `AP_PASS` | Recommended: change it from the default |
| `SINRIC_*` | Only if you want Google Home or Alexa |
| `RELAY_ACTIVE_LOW` | If the relays are **on** when the app says **off**, set it to `false` |
| `RELAY_PINS` | Only if you wire the relays to different pins |

---

## First boot

1. Upload the sketch and open **Serial Monitor** at **115200 baud**.
2. You'll see something like this:
   ```
   Connecting to Wi-Fi.....
   Connected! Open http://192.168.1.50
   Also try http://switchbox.local
   Google Home: connected to Sinric Pro
   Web server started.
   ```
3. Open that address on your phone. The phone must be on the **same Wi-Fi**.
4. **Tip:** in your browser, use *Add to Home Screen*. The page then opens full-screen like an app.

> **Android:** some Android phones can't open `.local` addresses. Use the IP address instead, and consider giving the board a fixed IP (DHCP reservation) in your router.

If the board **can't join your Wi-Fi** within 15 seconds:
- it starts a hotspot called **`SwitchBox-Setup`** (password `12345678`)
- connect your phone to it and open **http://192.168.4.1**
- it keeps trying your home Wi-Fi in the background. Once that connects, the hotspot turns off and Google Home comes online.

---

## Using the web app

### Switches page
- **Tap a card** to turn that switch on or off. A card glows in its colour when it's on.
- **All on / All off** control all four switches together.
- The **summary** at the top shows how many switches are on and which ones.
- **✎ (pencil)** opens the edit sheet. Change the name (up to 20 characters) and pick an icon, then **Save**.

### Device page
- **Google Home** status:
  - 🟢 *Connected · voice control ready*
  - 🟡 *Set up, connecting to the cloud…*
  - ⚪ *Not set up* (no Sinric Pro keys in the sketch)
- **Try saying:** example voice commands using your switch names
- **Network:** Wi-Fi name, signal strength, IP address and local address
- **Device:** uptime, channels on and firmware version

The status chip in the top-right corner shows **Online**, **Hotspot** or **Offline**.

---

## Google Home setup

Google Home connects to the board through **Sinric Pro**, a cloud service. The board keeps a secure connection open to Sinric Pro, and Google sends commands through it.

1. **Create an account** at <https://sinric.pro>.
2. **Credentials:** copy the **App Key** and **App Secret**.
3. **Devices → Add Device** (repeat for each switch you want on Google Home):
   - Device type: **Switch**
   - Name: what you'll say, e.g. *Light*, *Fan*, *Socket*, *Pump*
   - Copy the **Device ID** (24 characters)
4. Paste the key, secret and device IDs into the sketch, then upload.
5. Check Serial Monitor for `Google Home: connected to Sinric Pro`.
6. **Google Home app → ＋ → Works with Google**, search **Sinric Pro**, then sign in.
7. The switches appear in Google Home. Assign them to rooms.
8. Try: *"Hey Google, turn on the Light"* or *"Hey Google, is the Fan on?"*

**Notes**
- **Device limit:** Sinric Pro's free plan appears to allow **3 devices**. Check the current limit in your account. For a 4th switch on Google Home, upgrade your plan, or leave that ID as `""` so it works from the web app only.
- **Names:** voice names come from the **Sinric Pro website**, not from the web app's rename feature.
- **Language:** Sinric Pro lists Google Home support for English (US) and German.
- **Alexa:** the same Sinric Pro devices also work with the *Sinric Pro* Alexa skill.
- **Without internet**, Google Home won't work, but the web app still works on your home Wi-Fi.

---

## HTTP API

Every endpoint returns the full current state as JSON, so you can use them from browsers, scripts, Tasker, Home Assistant and similar tools. Channels are numbered **0–3** (Switch 1 = `ch=0`).

| Endpoint | What it does | Example |
|---|---|---|
| `GET /` | Web app | `http://switchbox.local/` |
| `GET /state` | Read current state | `/state` |
| `GET /toggle?ch=N` | Flip one switch | `/toggle?ch=0` |
| `GET /set?ch=N&on=0\|1` | Set one switch | `/set?ch=2&on=1` |
| `GET /all?on=0\|1` | Set all switches | `/all?on=0` |
| `GET /name?ch=N&n=TEXT&i=ICON` | Rename or change icon | `/name?ch=1&n=Ceiling%20Fan&i=1` |

**Icon numbers:** 0 Light · 1 Fan · 2 Socket · 3 Water/Pump · 4 TV · 5 AC · 6 Heater · 7 Power

**Example response (`/state`):**
```json
{
  "s": [1,0,0,1],                         // relay states
  "i": [0,1,2,3],                         // icon numbers
  "n": ["Light","Fan","Socket","Pump"],   // names
  "ip": "192.168.1.50",
  "ssid": "Home WiFi",
  "rssi": -58,                            // Wi-Fi signal in dBm
  "ap": 0,                                // 1 = hotspot mode
  "up": 3725,                             // uptime in seconds
  "gh": 2                                 // Google Home: 0 off, 1 connecting, 2 connected
}
```

> The API has **no password**. Anyone on your Wi-Fi can use it. Don't forward port 80 on your router to the board.

---

## How it works

```
 Phone browser ──HTTP──►┐
                        │      ┌──────────────┐      ┌──────────┐
 Scripts / Tasker ─────►├─────►│   ESP8266    ├─────►│ Relays   │
                        │      │  web server  │      └──────────┘
 Google Home ─► Sinric Pro ───►│  + EEPROM    │
             (cloud, WebSocket)└──────────────┘
```

- **All changes go through one function** (`setRelay`), so the web app, the API and Google Home always agree.
- When a change comes from the web app or the API, the board **reports it to Sinric Pro**, which keeps the Google Home app up to date.
- When a change comes from Google, the web app picks it up on its next refresh (within 2 s).
- **EEPROM layout** (256 bytes reserved):

  | Bytes | Contents |
  |---|---|
  | 0 | Magic byte `0xB6`, which marks the saved data as valid |
  | 1–4 | Relay states |
  | 5–8 | Icon numbers |
  | 16–179 | 4 names × 41 bytes (UTF-8, null-terminated) |

- The web page lives in flash memory (`PROGMEM`), so no extra filesystem upload is needed.
- Opening `ui_preview.html` on a computer runs the same page in **demo mode**, without a board.

---

## Troubleshooting

| Problem | Fix |
|---|---|
| `'D1' was not declared in this scope` | Use the current sketch, which uses GPIO numbers. Or select the NodeMCU or D1 mini board. |
| "Multiple libraries were found for SinricPro.h" | Only a warning. Delete the `SinricPro_Generic` library folder to remove it. |
| Relays are ON when the app says OFF | Set `RELAY_ACTIVE_LOW = false` |
| Relays click but the device doesn't switch | Check that the load is on **COM/NO**, not COM/NC |
| Board resets when the relays switch | Power supply too weak. Use a 5 V supply of at least 1 A, or power the relay module separately and join the grounds (GND). |
| `switchbox.local` doesn't open | Use the IP address shown in Serial Monitor (common on Android) |
| Page shows **Offline** | Phone isn't on the same Wi-Fi, or the board lost power or Wi-Fi |
| Board stays in hotspot mode | Wrong Wi-Fi name or password, or the network is 5 GHz. The ESP8266 only supports **2.4 GHz**. |
| Google Home shows *Not set up* | `SINRIC_APP_KEY` still says `YOUR_APP_KEY` |
| Google Home stuck on *connecting* | Wrong key or secret, no internet, or the board's clock or DNS was blocked by the router. Check Serial Monitor. |
| Google doesn't find a switch | That Device ID is empty or wrong in the sketch, or the plan's device limit has been reached |
| Names reset after re-flashing | Only happens if the EEPROM layout changes. Rename the switches again in the app. |

---

## Safety

⚠️ **This project can switch mains voltage (230 V / 110 V). Mains can kill.**

- Do all wiring with the power **unplugged**.
- Put the relay board inside a **closed, non-conductive box**. Keep the low-voltage side apart from the mains side.
- Use wire and a **fuse** rated for the load. Check the relay's rating (typically 10 A at 250 V AC, and much less for motors and pumps).
- For pumps, motors and ACs (inductive loads), use a contactor or SSR driven by the relay.
- If you're not sure, ask a qualified electrician to do the mains wiring.

---

## Files

| File | Purpose |
|---|---|
| `esp8266_switchbox.ino` | Firmware, with the web app built in |
| `ui_preview.html` | The same web app in demo mode, to open on a computer |
| `screens.png` | Screenshots of the web app |
| `README.md` | This document |

**Firmware version:** Switch Box v2. Tested to compile with ESP8266 core 3.1.2 and SinricPro 5.x, on the NodeMCU 1.0 and Generic ESP8266 board settings.
