# ESP32-S3 32-Channel Modbus RTU Relay Controller

Firmware for an ESP32-S3 (Mini / D variants) that drives **four 8-channel Modbus RTU relay boards**
(32 relays, Modbus IDs 1-4) through an RS485 transceiver. You can control it from a local web UI, from schedules and
over MQTT. Every unit names itself after its own MAC address, so many identical controllers can share
one network and one broker.

## 1. Wiring

```
ESP32-S3            MAX485 module                Relay boards (daisy-chained)
GPIO17 (TX) ──────► DI
GPIO18 (RX) ◄────── RO
GPIO21      ──────► DE + RE (tied)               A ─── A ─── A ─── A
3V3 / GND   ──────► VCC / GND                    B ─── B ─── B ─── B
                    A / B  ──────────────────────┘   (120 Ω termination at the far end)
```

The pins depend on the board selected in Arduino IDE:

| Board (Tools → Board) | TX → DI | RX ← RO | DE + RE |
|---|---|---|---|
| ESP32-S3 (Mini, "D", USB-OTG boards) | GPIO17 | GPIO18 | GPIO21 |
| **ESP32 Dev Module** (DevKitC, WROOM-32) | GPIO17 (**TX2**) | GPIO16 (**RX2**) | GPIO21 (D21) |

* At boot the Serial Monitor shows the pins in use, e.g. `[MB] RS485 on ESP32-D0WD-V3: UART2 RX=GPIO16 TX=GPIO17 DE/RE=GPIO21, 9600 baud 8N1`.
* Change the pins in `config.h` (`RS485_RX_PIN`, `RS485_TX_PIN`, `RS485_DE_RE_PIN`, per chip). On ESP32 **WROVER** modules GPIO16/17 are used by the PSRAM; use other pins, e.g. RX = 25, TX = 26.
* With an **auto-direction** RS485 board (one that has no DE/RE pin), set `RS485_DE_RE_PIN` to `-1`.
* Many MAX485 modules are 5 V parts. Use a 3.3 V-tolerant transceiver (MAX3485 or SP3485), or level-shift the RO line.
* Join the RS485 GND / reference of all boards together.
* Board count is `NUM_MODULES` in `config.h` (default 4). Relay *n* is on board ID `(n-1)/8 + 1`: board 1 = relays 1-8, 2 = 9-16, 3 = 17-24, 4 = 25-32. Relay states are 32-bit masks, so 4 boards (32 relays) is the maximum; fewer boards also work.

## 2. Libraries (Arduino Library Manager)

| Library | Author | Tested version |
|---|---|---|
| ModbusMaster | Doc Walker | 2.0.1 |
| PubSubClient | Nick O'Leary | 2.8 |
| ESP Async WebServer | ESP32Async | 3.13.0 |
| Async TCP | ESP32Async | 3.6.1 |
| ArduinoJson | Benoit Blanchon | 7.4.2 |

Board package: **esp32 by Espressif, 3.x or 4.x** (builds with 3.1.1, 3.3.12 and 4.0.0).

The sketch also builds with the legacy **me-no-dev ESPAsyncWebServer 1.2.4 / AsyncTCP 1.1.1**. The ESP32Async
versions are still recommended, since they are the maintained fork. Install only **one** ESPAsyncWebServer:
if an old copy sits in `Documents\Arduino\libraries`, delete it before installing the ESP32Async one.
Board: *ESP32S3 Dev Module* (or your exact board). Set **USB CDC On Boot: Enabled**.
The firmware uses up to 1.18 MB of flash with core 3.3.12 and 1.25 MB with 4.0.0. Both fit the default 4 MB partition scheme (1.31 MB app).

## 3. First boot

1. Power up. The unit starts in **WIFI_AP_STA** mode. The AP SSID is the MAC address (e.g. `A1B2C3D4E5F6`) and the password is `12345678`.
   (The requested `123456` is not possible: WPA2 needs at least 8 characters.)
2. Connect to the AP and browse to `http://192.168.4.1`. Log in as **admin / admin**.
3. Open **Config** and set the WiFi network, MQTT broker, Device ID, Location and timezone. Click *Save & reboot*.
   For WiFi, click **Scan** next to the SSID field to list nearby networks (strongest first, 🔒 = password needed) and click one to fill in its name. You can also type the SSID by hand, which is needed for hidden networks.
   While the scan runs (a few seconds), a phone connected to the AP may lose the page briefly; it reconnects by itself.
   **Network:** the device uses **DHCP** by default. To give it a fixed address choose **Static** and fill in IP address, subnet mask, gateway and (optionally) DNS 1/2; DNS 1 left blank uses the gateway. *Copy current settings* fills the fields with what DHCP assigned, so you usually only change the IP. The page and the device both check that the address, mask and gateway fit together. Use an address outside the router's DHCP range (or reserve it in the router). If the unit can't be reached afterwards, connect to its AP within 5 minutes of power-up at `http://192.168.4.1` and switch back to DHCP.
4. **Change the admin password** on the Account tab (recommended; the UI does not remind you).
5. Assign the Modbus addresses (next section).

The AP stays up for 5 minutes after boot. After that it is turned off, but only if *AP auto-off* is enabled **and**
the station is connected. If the station connection is down for 60 s, the AP comes back by itself.
This way the unit can never become unreachable.

## 4. Modbus address assignment (fixing the "conflict at startup" problem)

All boards ship with the same address, so several of them on one bus collide. The address command goes to the
broadcast address `0x00`, which **every** connected board obeys. Assign addresses one board at a time:

1. Connect **only one** board to the bus.
2. Go to Config → *Modbus address assignment* → **Read address**.
3. Click **Set ID 1** (relays 1-8), **Set ID 2** (relays 9-16), **Set ID 3** (relays 17-24) or **Set ID 4** (relays 25-32). The firmware reads the address back to verify it.
4. Label the board, disconnect it, and repeat for the next one.
5. Connect all four boards and click **Scan**. It should report IDs `1, 2, 3, 4`.

Frames sent (these match the vendor sheet):
`00 10 00 00 00 01 02 00 01 6A 00` sets ID 1, `00 03 00 00 00 01 85 DB` reads the address.

## 5. MQTT API

`<id>` is the Device ID (default `relay-` followed by the last 6 MAC hex digits). The Location is **not** part of any topic.

| Direction | Topic | Payload |
|---|---|---|
| → device | `cmnd/<id>/relay/<1..32>` | `ON`, `OFF`, `TOGGLE`, `1`, `0` |
| → device | `cmnd/<id>/relay/all` | `ON` / `OFF`: online boards only, one relay every 0.5 s |
| → device | `cmnd/<id>/time` | Unix epoch seconds (UTC), or `{"epoch":1766160000}` |
| → device | `server_data/timeSync` (shared, set in Config → Time) | `{"time": "2026-12-20T16:31:18+08:00"}` — server time broadcast |
| → device | `cmnd/<id>/state` | anything: republishes the relay states (installed boards) |
| device → | `stat/<id>/relay/<n>` | `ON` / `OFF`, **retained**, published on every confirmed change |
| device → | `stat/<id>/event` | `{"relay":5,"name":"Pump","state":"ON","source":"web\|mqtt\|schedule\|restore\|modbus","time":"..."}` |
| device → | `stat/<id>/time` | `{"result":"updated\|unchanged\|rejected","local":"..."}` |
| device → | `tele/<id>/heartbeat` | every 10 s: `id, name, location, mac, fw, uptime, rssi, ip, heap, time, epoch, relays (bitmask, bit 0 = relay 1), names[] (32 relay names, names[0] = relay 1), modules[], modEn[], ap` |
| device → | `tele/<id>/LWT` | `Online` / `Offline` (retained, Last Will) |

Example:
```bash
mosquitto_pub -h broker -t cmnd/relay-a1b2c3/relay/5 -m ON
```
```bash
mosquitto_sub -h broker -v -t 'stat/relay-a1b2c3/#' -t 'tele/relay-a1b2c3/#'
```

Feedback goes out **only after the relay board has acknowledged** the Modbus write. If a write fails (for example,
the board is offline), no state change is published. The firmware also reads back every board's coils every 5 s.
Changes that happen outside this controller are therefore published too, with source `modbus`.

## 6. Time

* The internal RTC is used for schedules. Pick the local timezone from the list in Config → Time (or choose Custom and type a POSIX TZ string).
* Sources: the shared MQTT server-time topic (default `server_data/timeSync`, payload `{"time": "2026-12-20T16:31:18+08:00"}`; ISO-8601 with an offset or `Z`, a `timeSync = ` prefix is tolerated, blank topic = off), MQTT `cmnd/<id>/time`, the web UI (the browser clock is pushed automatically on every dashboard load, or with *Sync time*), and optionally NTP.
* An external timestamp is only applied when it differs from the RTC by **more than 5 s**.
* Schedules do not run until the clock has been set once.

## 7. Web UI and roles

| | Admin | User |
|---|---|---|
| Dashboard: toggle relays, All ON/OFF | ✔ | ✔ |
| View schedules | ✔ | ✔ |
| Edit schedules | ✔ | ✖ |
| Download schedules (CSV) | ✔ | ✔ |
| Upload schedules (CSV) | ✔ | ✖ |
| Config, relay names, Modbus tools, reboot, factory reset | ✔ | ✖ |
| User admin (add, delete, reset password, change role) | ✔ | ✖ |
| Change own password | ✔ | ✔ |

* Sessions: a random 128-bit token in an `HttpOnly; SameSite=Strict` cookie, with a 30-minute idle timeout.
* Passwords are stored as salted SHA-256 hashes.
* After 5 failed logins, logins are blocked for 30 s.
* The last admin cannot be deleted or demoted.
* **Password changes** happen on the Account tab: current password, then the new one twice (they must match and differ from the current one).
* **Password resets:** on Users, *Reset password* gives the user a random 10-character temporary password, shown once to the admin, and logs them out everywhere. A new user created by an admin gets the admin's initial password. Users change their password on Account. Admins can't reset their own password this way; they use Account.
* The page is served over plain HTTP, so keep the controller on a trusted or segmented network.

## 8. Persistence and fail-safe

* Everything is stored in NVS (Preferences): config, schedules, users, relay names, and the last relay state. Relay-state writes are debounced by 2 s to limit flash wear.
* **Staggered power-up:** after a reboot the controller first reads each board. It switches OFF any relay that should be off, then switches ON the relays that should be on **one at a time, 0.5 s apart**. If the ESP reboots while the boards stay powered, relays that are already correct are not touched.
* *All ON* and *All OFF* (dashboard and MQTT `relay/all`) are staggered the same way, one relay every 0.5 s, and only act on boards that are **online**. Relays already in the target state are skipped without waiting. Offline boards are not touched and keep their saved state, so they don't switch later when they come back.
* **Boards that are not connected:** in Config → Relay boards, untick any board (Modbus ID 1-4) that isn't installed and click Save boards (applies at once, no reboot; a board that is ticked again gets its saved relay states re-applied, 0.5 s apart). A disabled board is never polled or written (no 2 s Modbus timeouts) and is hidden from the Dashboard. Web, MQTT and schedule commands for its relays are ignored (the web API returns an error, MQTT and schedules log it), All ON/OFF skips it, and its relays are not published on MQTT. Its saved relay states are kept, so ticking it again restores them. Its relay names show greyed out as *Not Installed* and can't be edited (the saved names are kept); the names CSV still has all 32 rows, with `Not Installed` for those relays, and such rows are skipped when loading. The heartbeat's `modEn` array shows which boards are enabled. At least one board must stay enabled.
* **Schedules:** when several rows fire in the same minute, their relays are switched one at a time, 0.5 s apart, for ON and OFF alike (OFFs first, then ONs, each in relay order). Relays already in the wanted state are skipped without waiting. If a relay's board is offline, its scheduled state is remembered and applied when the board comes back. A row firing on its own switches immediately.
* **Relay names CSV:** in Config → Relay names, **↓ CSV** downloads all names as `relay,name` (e.g. `1,Hall lights`) and **↑ CSV** fills in the name boxes from a file; click **Save names** to keep them. Only the relays listed in the file change, and a blank name clears that relay's name. Header row optional, `;` also works, max 24 characters per name. If any line is wrong (relay outside 1-32, listed twice, name too long) nothing is loaded and the bad lines are listed.
* **Schedules CSV:** on the Schedules tab, **↓ CSV** downloads the list (it opens in Excel) and **↑ CSV** loads a file in its place. A loaded file only replaces the list on screen: check it, then click **Save**. Format:

  ```
  enabled,relay,name,time,action,days
  1,3,Pump,07:00,ON,Mo Tu We Th Fr
  1,3,Pump,19:00,OFF,Mo Tu We Th Fr
  0,12,Lights,06:15,ON,Weekends
  ```

  `enabled` is 1/0 (blank = 1), `relay` is 1-32, `time` is 24-hour `HH:MM` (`7:00 AM` and `19:00:00` also work), `action` is ON/OFF, and `days` is two-letter days separated by spaces, or `Daily`, `Weekdays` or `Weekends`. The `name` column is only there for reading and is ignored when loading. Columns can be in any order if the header row is present; without a header the order above is assumed (or just `relay,time,action,days`). `;` instead of `,` also works. If any row is wrong, nothing is loaded and the bad lines are listed. At most 64 rows.
* If a board drops offline (for example, its supply is cycled), it is polled every 30 s. When it answers again, its saved state is re-applied with the same stagger.
* Factory reset: Config → System, or hold the BOOT button (GPIO0) for 10 s.

## 9. Code layout

| File | Purpose |
|---|---|
| `ESP32_Modbus_Relay_Controller.ino` | setup/loop, event → MQTT feedback, debounced save |
| `config.h` | pins, timing, limits |
| `settings.*` | NVS persistence |
| `relays.*` | Modbus task (sole owner of RS485), command and event queues, restore, address tool |
| `scheduler.*` | daily/weekly events |
| `timekeeping.*` | RTC, timezone, >5 s drift rule |
| `wifi_net.*` | AP_STA, AP window, mDNS (`http://<id>.local`) |
| `mqtt.*` | topics, heartbeat, LWT |
| `auth.*` | users and sessions |
| `web.*`, `web_pages.h`, `logo.h` | HTTP API, embedded single-page UI (no CDN, so it works on the AP network) and the logo served at `/logo.png` |

**Concurrency:** web handlers run in the AsyncTCP task and only *enqueue* commands. A dedicated FreeRTOS task
owns the RS485 bus. ModbusMaster's fixed 2 s timeout for an offline board therefore never stalls the web UI or MQTT.
Confirmed changes come back to `loop()` through a queue, and `loop()` publishes them with PubSubClient (which is not thread-safe).
