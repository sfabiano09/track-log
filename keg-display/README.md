# KEG grip-tester display

Software for the new screen on the KEG grip tester. It replaces the DFI2 indicator: it reads the
NTT 500 N load cell through an Adafruit NAU7802 amplifier, draws each pull's force curve, works out the
**grip average** (the steady part after the breakaway spike), and uploads every pull to the Track Log
Firebase database so Track Log Live can attach it to a reading with **Add KEG**.

Nothing on the tester changes: the load cell's DB9 plug moves from the DFI2 to the new DB9 breakout,
and the DFI2 can be plugged back in at any time.

## What it does

- **Event setup:** pick the track once a week (Settings). It sets the time zone too.
- **Lane and Location buttons** on the top bar, with the same choices as Track Log Live
  (L, R, 1-4 / Starting line, 10, 60, 80, 125, 330 ft). They remember the last choice.
- **Each pull:** press the tester's green button as usual. The display spots the pull by itself,
  draws the curve, and shows grip average, breakaway peak, variation and the averaging window.
- **Auto-zero** just before each pull (can be turned off), with the zero reading saved for drift checks.
- **Check:** stand the tester on end; green if it reads 4565 +/- 20.
- **Compare:** average and spread of the last 10 pulls (for the side-by-side with the DFI2).
- **Saved on the display first**, then uploaded over the phone hotspot. If there's no signal, pulls wait
  and upload later. The last 300 uploaded pulls also stay on the display as a backup.

Each pull uploads to `events/{race id}/keg/{pull id}`, where the race id is the same one Track Log uses
(for example `pomona-2027-03-10`). Fields: `date`, `time`, `day`, `track`, `lane`, `loc` (the Track Log
field it fills: `slKeg`, `k10`, `k60`, `k80`, `k125`, `k330`), `avg`, `peak`, `var`, `winStart`, `winEnd`,
`dur`, `zero`, `curve` (25 points per second), `rate`, `ok`, `problem`, `dev`, `updatedAt`.

## Files

| File | What it is |
|---|---|
| `KegDisplay.ino` | Main program: starts everything, saves each pull |
| `config.h` | Settings you might change (reference 4565, thresholds) and the pick lists |
| `secrets.example.h` | Copy to `secrets.h` and fill in Wi-Fi and Firebase passwords (never uploaded to GitHub) |
| `measure.*` | Reads the load cell 320 times a second and spots each pull |
| `analysis.*` | Works out peak, averaging window, grip average and variation |
| `nau7802.*` | Talks to the amplifier |
| `store.*` | Settings and the saved-pull queue |
| `cloud.*` | Wi-Fi, clock, Firebase upload |
| `ui.*` | The touchscreen |
| `board_waveshare43.cpp` | The only board-specific part |

## Build day: step by step

These steps happen once, on your laptop, with the display plugged in by USB-C. Claude will walk
through each one with you; this is the reference copy.

1. **Install Arduino IDE 2** from arduino.cc.
2. **Add ESP32 support:** Tools > Board > Boards Manager, search `esp32`, install **esp32 by Espressif
   Systems** (version 3.x).
3. **Install libraries:** Tools > Manage Libraries, install:
   - **ESP32_Display_Panel** (by Espressif); accept its helper libraries when asked
   - **lvgl**, version **8.4.x** (not 9)
   - **ArduinoJson** (by Benoit Blanchon), version 7.x
4. **LVGL settings file:** in your Arduino `libraries` folder, copy `lvgl/lv_conf_template.h` to
   `libraries/lv_conf.h` (next to the `lvgl` folder, not inside it). Open it and change:
   - `#if 0` at the top to `#if 1`
   - `LV_COLOR_DEPTH` to `16`
   - `LV_FONT_MONTSERRAT_20`, `_28` and `_48` to `1`
4b. **Get this software:** on GitHub, switch the branch to `keg-display`, then **Code > Download ZIP**.
   Extract it and copy the `keg-display\KegDisplay` folder into `Documents\Arduino`, so it sits next to
   the `libraries` folder: `Documents\Arduino\KegDisplay\KegDisplay.ino`.
5. **Board files:** from the ESP32_Display_Panel library's LVGL v8 example (File > Examples > ESP32_Display_Panel),
   copy `lvgl_v8_port.h`, `lvgl_v8_port.cpp` and `esp_panel_board_supported_conf.h` into the
   `KegDisplay` folder. In `esp_panel_board_supported_conf.h`, set `ESP_PANEL_BOARD_DEFAULT_USE_SUPPORTED`
   to `1` and remove the `//` in front of `#define BOARD_WAVESHARE_ESP32_S3_TOUCH_LCD_4_3`.
   In `lvgl_v8_port.h`, put `//` in front of the `LVGL_PORT_BUFFER_MALLOC_CAPS ... (MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)`
   line and remove the `//` from the `(MALLOC_CAP_SPIRAM)` line below it (frees internal RAM so the upload's
   secure connection works).
6. **Passwords:** copy `secrets.example.h` to `secrets.h` and fill in your phone hotspot name and password,
   and the KEG Firebase login (next section).
7. **Board settings** (Tools menu): Board **ESP32S3 Dev Module**, Flash Size **8MB**, PSRAM **OPI PSRAM**,
   Partition Scheme **8M with spiffs**, USB CDC On Boot **Enabled**. Port: the one that appears when you
   plug into the display's **UART** USB-C port.
8. **Upload:** open `KegDisplay.ino`, press Upload (the arrow). The first build takes several minutes.
9. **First run checks:** the screen shows the main page. "Live" changes when you press on the load cell
   bracket. If it says "Amplifier not answering", recheck the I2C wires (Wiring tab).
10. **Calibrate:** Settings > lay the tester flat > **Step 1**. Stand it on end, let it settle > **Step 2**.
    Then Check should read about 4565.
11. **Side-by-side:** 5 pulls with the DFI2, 5 with the display, 5 and 5 again, on fresh spots close together.
    Use Compare to read the display's average and spread.

**If the first build shows errors** they are most likely in `board_waveshare43.cpp` (the library's names
can change between versions) or the I2C sharing with the touch chip. Send Claude the red error text.

## Firebase setup (one time, in the Firebase console)

The display gets its **own login** so the Edit password never has to live on the tester.

1. Firebase console > **Authentication** > Users > **Add user**: email `keg@tracklog.team`, a new password.
   Put that password in `secrets.h`.
2. Firebase console > **Firestore** > **Rules**. The rules in use (published Dec 3, 2026):

```
rules_version = '2';
service cloud.firestore {
  match /databases/{database}/documents {
    // Team logins (Edit and View): read everything. Only Edit can change anything.
    match /{doc=**} {
      allow read: if request.auth != null
                  && request.auth.token.email != 'keg@tracklog.team';
      allow write: if request.auth != null
                   && request.auth.token.email == 'edit@tracklog.team';
    }
    // KEG display: can add and update its own pulls, nothing else.
    match /events/{eid}/keg/{kid} {
      allow create, update: if request.auth != null
                            && request.auth.token.email == 'keg@tracklog.team';
    }
  }
}
```

## Notes and limits

- **Clock:** set from the internet whenever the display joins Wi-Fi. Pulls made before that (same power-on)
  are dated automatically once it connects. If the board can't keep time while off, a small clock module
  can be added later.
- **Security:** uploads use HTTPS without checking the server certificate, to keep setup simple.
- **Units:** the display shows the same counts as the DFI2 (it is calibrated to the DFI2's 4565 on-end reading).
- **Breakaway peak** reads somewhat higher than the DFI2's PEAK, because the DFI2 smooths quick spikes.

## Laptop setup changes (Dec 22, 2026) — needed for every display

- **esp32 board package 3.2.0** (not newer), with the `high_perf` files swapped in: download
  `https://dl.espressif.com/AE/esp-arduino-libs/esp32-3.2.0-h.zip`, extract to a short folder (e.g. `C:\h`),
  then replace `esp32s3` inside `%LOCALAPPDATA%\Arduino15\packages\esp32\tools\esp32-arduino-libs\idf-release_v5.4-2f7dcd86-v1`
  with the one from the zip (keep the original as a backup). Fixes the grainy / shifted screen.
- After changing the board package, re-check Tools: ESP32S3 Dev Module, Flash 8MB, OPI PSRAM,
  8M with spiffs (3MB APP/1.5MB SPIFFS), USB CDC On Boot Enabled.
- `libraries\lv_conf.h`: `LV_MEM_CUSTOM 1`, and in its `#else` part:
  `LV_MEM_CUSTOM_INCLUDE <esp_heap_caps.h>`, `LV_MEM_CUSTOM_ALLOC(s) heap_caps_malloc(s, MALLOC_CAP_SPIRAM)`,
  `LV_MEM_CUSTOM_FREE heap_caps_free`, `LV_MEM_CUSTOM_REALLOC(p, s) heap_caps_realloc(p, s, MALLOC_CAP_SPIRAM)`.
- `lvgl_v8_port.h`: buffer caps `(MALLOC_CAP_SPIRAM)`, `LVGL_PORT_TASK_STACK_SIZE (16 * 1024)`.
