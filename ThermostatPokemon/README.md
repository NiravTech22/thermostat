# Pokémon Servo Thermostat — integrated ESP32 sketch

The supplied servo thermostat, `Control.h`, Wi-Fi access-point API, mechanical dial and Pokémon LCD renderer are combined into one project. Open `ThermostatPokemon.ino` and keep all included `.cpp` and `.h` files beside it. Do not append either old sketch or leave additional `.ino` tabs in this folder.

## Required wiring — classic ESP32

| Connection | GPIO / terminal |
| --- | --- |
| Thermistor divider output | GPIO34 — unchanged |
| Servo signal | GPIO18 — unchanged |
| Potentiometer center terminal / wiper | **GPIO32** |
| Potentiometer outer terminals | **3.3 V and GND**, never 5 V |
| LCD BLK / backlight control | **GPIO15** |
| LCD reset | GPIO4 |
| LCD DC / CS | GPIO2 / GPIO5 |
| LCD SCK / MOSI | GPIO19 / GPIO23 |

A 10 kΩ linear potentiometer is suitable. Reversing its outer terminals reverses the turning direction; alternatively change `Board::reversePot` in `BoardConfig.h`.

The potentiometer uses GPIO32, LCD reset uses GPIO4, and the backlight uses GPIO15 to match your wiring. The backlight must be connected to the controllable BLK input for the timeout to work. Keep your existing separate servo power and common ground arrangement. GPIO15 is a classic ESP32 strapping pin; verify the board still boots with the LCD connected, and disconnect BL during upload if it interferes with booting.

GPIO32 is ADC1 on the classic ESP32 and can be read while Wi-Fi runs. GPIO4 is ADC2 and conflicts with Wi-Fi ADC use, in addition to the reset-pin conflict. See [Espressif's ESP32 GPIO documentation](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/peripherals/gpio.html).

This mapping is **not for ESP32-S3**. GPIO34 is not the same ADC input on an S3. The project deliberately rejects non-classic ESP32 targets; use the ESP32 Dev Module/your matching classic ESP32 board profile.

## What the dial and screen do

- Large number: **target temperature**, 10.0–30.0 °C in 0.1 °C increments.
- Small top line: measured room temperature, or `--.-` for invalid readings.
- Status capsule: OFF, AUTO / ON CMD, AUTO / IDLE, restart countdown, servo movement or fault. ON CMD means a commanded position, not physically verified heating.
- Characters: Pikachu, Squirtle, Bulbasaur, Charmander, Eevee and Gengar rotate every eight seconds. Artwork and fonts are embedded and work offline.
- After **5,000 ms without detected dial movement**, the backlight goes LOW and all LCD drawing stops. This is backlight sleep, not complete LCD power removal or ESP32 deep sleep.
- Filtered dial movement immediately requests backlight wake and a refreshed screen. Eight ADC readings, a light filter, a 24-count movement threshold and two confirmations reject small stationary noise. Detection is typically tens of milliseconds for a clear turn; very slow/small movements need to accumulate past the threshold. Hardware latency remains unmeasured.
- The internal Pokémon carousel continues tracking time while the LCD is dark. A sleeping display performs no SPI drawing. A stationary screen sleeps before the eight-second carousel interval; keep turning the dial to watch rotations, or wake it later to see the current character.
- Current room readings and control state refresh while the screen is awake. API requests and sensor changes do not reset the inactivity timer or wake a sleeping screen.

The renderer composes one 12-row section per loop, using an 8,640-byte buffer. There is no blank erase pass. Sensor, servo and HTTP processing run between sections. A complete redraw is still sequential and not hardware double buffering.

## Preserved control behavior

| Setting | Value |
| --- | --- |
| Servo ON / OFF | **30° / 180°** |
| Servo PWM / pulses | 50 Hz; 500–2500 µs |
| Servo travel time before detach | 700 ms |
| Temperature sampling | Every 250 ms; 32 measurements, 200 µs spacing |
| Divider / thermistor calibration | 3300 mV; 10 kΩ fixed; 30 kΩ NTC at 25 °C; beta 3950 |
| ADC validation | Reject below 150 mV or above 3050 mV |
| Restart delay | 30 seconds OFF |
| Restart temperature | At least 0.5 °C below target |
| Overtemperature cutoff | 35 °C |
| Fault reset temperature | Must be below 32 °C, subject to original checks |

Boot commands the servo OFF, restores the saved target, and leaves AUTO disabled. The initial potentiometer reading only establishes a baseline: it never changes the saved target or enables heating. Genuine filtered dial movement updates the target and attempts to enable AUTO, preserving your mechanical-dial intent. Faults remain latched and cannot be cleared by turning the dial. Set `Board::enableOnDial = false` if you want rotation to change only the target and wake the display, with enabling handled through the API.

**Screen sleep does not turn the heater off.** Regulation, thermistor sampling, safety checks, servo travel and API service continue while the screen is dark. To disable AUTO, use the existing authenticated `/api/off` endpoint.

Dial targets are applied immediately but saved after one second of quiet, avoiding flash writes on every movement. Power loss before that save can restore the previous saved target; boot is still OFF. A stationary pot does not overwrite a target set by the API. The next detected physical turn uses the pot's absolute position, so it may jump from the API target to the corresponding dial temperature.

## Wi-Fi and API

The exact AP model from your supplied code is retained: `ServoThermostat-...`, Wi-Fi AP mode, up to two clients, the existing `thermostat` Preferences namespace, saved `target` and saved `key`. This project does not switch to your home router and does not restore a web UI.

Every API request requires `X-Control-Key`:

| Method | Route | Behavior |
| --- | --- | --- |
| GET | `/api/status` | Existing status fields plus `displayAwake` |
| POST | `/api/settings` | Form fields `target` (10–30) and `mode` (`auto` or `off`) |
| POST | `/api/off` | Disable AUTO and command OFF, unless actuator fault prevents it |
| POST | `/api/reset` | Resample and attempt to clear a recoverable fault; leaves AUTO disabled |

Invalid requests return 400, authentication failure 401, uncleared faults 409. API settings are saved immediately; a failed preferences write returns 500 and is retried later. Target changes are already applied in that failure case. Existing status field names and fault strings are preserved.

Serial Monitor at 115200 baud reports SSID and actual AP address. An existing saved key is reused without printing it. On first setup only, a newly generated key is printed to the local USB Serial Monitor so you can record the AP password/API key. Keep that key private.

## Upload

1. Extract the ZIP into a new folder; open `ThermostatPokemon/ThermostatPokemon.ino`.
2. Keep `ThermostatApp.cpp`, `PokemonDisplay.cpp`, `BoardConfig.h`, `Control.h`, `Dial.h`, the interface headers and `ui_assets.h` beside the sketch.
3. Use your working ESP32 Arduino board package, ESP32Servo, Arduino_GFX and **the same GC9B72 driver that compiled your existing code**. WiFi, WebServer and Preferences come with the ESP32 core.
4. Confirm the potentiometer and backlight wiring above; select your classic ESP32 board and port; compile and upload.
5. At startup, check that the LCD shows the restored target and OFF state. Turn the dial to set a target, and stop turning for five seconds to check sleep. Turn it again to wake.

No Python, SD card, PSRAM, asset downloads or additional font library is required to upload/run. Pixel/glyph assets occupy about 548 KiB of flash, in addition to Wi-Fi, application and library code. The default 4 MB ESP32 partition has only a 1.25 MiB app slot and is too small for this sketch. In Arduino IDE, select **Tools > Partition Scheme > Huge APP (3 MB No OTA/1 MB SPIFFS)**; no OTA updater is implemented here. The project build task uses the matching `PartitionScheme=huge_app` option.

If `Arduino_GC9B72.h` is missing, restore your existing custom driver. It is not bundled. Do not substitute a GC9A01 driver.

## Validation

The actual application and display source were compiled as separate C++ translation units against desktop hardware adapters with `-Wall -Wextra -Werror`. Integration tests also ran with AddressSanitizer and UndefinedBehaviorSanitizer. Tests exercise startup OFF and saved-target retention; thermistor calibration; 5-second timeout/wake; small ADC noise; pot endpoints; continued regulation and API polling while asleep; 30-second restart lockout; immediate OFF at target; servo travel/angles; sensor/overtemperature/actuator faults; reset; authenticated API requests and invalid inputs; deferred persistence and failed-write retry; millisecond rollover; and all six screen compositions. The renderer is limited to one tile per loop call.

Run the included desktop tests on Linux with g++: `bash tools/run_host_checks.sh`.

**This is not a completed ESP32 firmware build or hardware test.** The Arduino CLI index download was blocked in the build environment, and your installed GC9B72 driver is unavailable here. Desktop tests do not verify that driver's initialization, real SPI timing, ADC noise, physical servo position or the electrical backlight interface. Verify on your board before relying on the combined controller.

## Credits

Pokémon artwork is from the [PokéAPI sprites repository](https://github.com/PokeAPI/sprites), official-artwork IDs 25, 7, 1, 4, 133 and 94, retrieved November 5, 2026. Characters/artwork belong to their respective rights holders, including Nintendo, Creatures and GAME FREAK. Rasterized font: Nimbus Sans, URW Base35; see `FONT-LICENSE.txt`. The graphics assets are reused from the earlier Thermal / 01 design.
