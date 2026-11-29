# ESP32 Servo Thermostat
<img width="450" alt="IMG_9269 (1)" src="https://github.com/user-attachments/assets/d575af45-a7bf-46a3-815b-7e9ce5f16935" />

An ESP32 thermostat that reads temperature with an NTC thermistor, allowing for integration with existing outdated heating elements. Allows for addition of wireless connection with an NFC module, letting you set the temperature to your desired comfort temperature from anywhere. Shows its readings on a 360x360 round LCD.

Some recent additions:
- Adaptive RLS => Learns heating/cooling rates every 30 seconds and accelerates learning after sustained unexpected changes.
- Parallel linear regression => Learns everyday thermal defaults using a three-day data half-life, saved across reboots.
- Disturbance handling =>	Flags unexpected cooling/warming and pauses baseline learning for an hour to limit contamination from temporary disturbances.
Diagnostics	Reports => both models and five-minute forecasts through Serial and authenticated /api/thermal.



## Parts List

| Qty | Part | Details | Notes |
|---|---|---|---|
| 1 | ESP32 dev board | Classic ESP32 (e.g. ESP32 Dev Module) | Main controller |
| 1 | GC9B72 round TFT display | 2.1", 360x360, 4-wire SPI, 10-pin (GND, VCC, SCL, SDA, RST, DC, CS, BL, SDO, TE) | 3.3V only, no onboard regulator |
| 1 | MG-series servo | Metal gear servo | Physically flips the heater switch |
| 1 | NTC thermistor | 30 kΩ nominal at 25°C, Beta = 3950 | Temperature sensor |
| 1 | Fixed resistor | 10 kΩ | Thermistor voltage divider |
| 1 | Potentiometer | 10 kΩ linear (recommended) | Dial for the temperature setpoint |
| 1 | External power supply | 5-6V, rated for the servo's stall current | Powers the servo; do not use the ESP32's 3.3V rail |
| 1 | Electrolytic capacitor | 470-1000 µF (recommended) | Across servo power and ground, absorbs current spikes |
| 2 | Ceramic capacitor | 0.1 µF (recommended) | One on the thermistor ADC pin, one on the potentiometer wiper, to reduce noise |
| - | Breadboard and jumper wires | | Keep SPI wires short |

## Wiring

| Part | Pin | ESP32 |
|---|---|---|
| Display | VCC | 3V3 |
| Display | GND | GND |
| Display | SCL | GPIO19 |
| Display | SDA | GPIO23 |
| Display | RST | GPIO4 |
| Display | DC | GPIO2 |
| Display | CS | GPIO5 |
| Display | BL | GPIO15 |
| Display | SDO, TE | Not connected |
| Servo | Signal | GPIO18 |
| Servo | Power | External 5-6V supply (ground shared with ESP32) |
| Thermistor divider | Midpoint | GPIO34 (3V3 → 10 kΩ → GPIO34 → 30 kΩ NTC → GND) |
| Potentiometer | Wiper | GPIO35 (outer legs to 3V3 and GND) |



(simplified) Wiring Diagram: 

<a href="https://github.com/user-attachments/assets/4dab2d62-95bb-4f80-b40c-e7723217ac9f">
  <img width="450" alt="ESP32 thermostat wiring diagram" src="https://github.com/user-attachments/assets/4dab2d62-95bb-4f80-b40c-e7723217ac9f" />
</a>




## Display Design

<img width="1120" height="770" alt="ThermalPokemon_Preview" src="https://github.com/user-attachments/assets/796e222d-706f-4978-a308-3357b6b6d1f7" />


## Libraries

- [GFX Library for Arduino](https://github.com/moononournation/Arduino_GFX) (by moononournation)
- [Arduino_GC9B72](https://github.com/MaliosDark/Arduino_GC9B72) (GC9B72 display driver)
- ESP32Servo



## Notes

- GPIO2, GPIO5 and GPIO15 are boot-strapping pins. If an upload fails, disconnect the display's DC, CS and BL wires, upload, then reconnect.
- The display's SPI clock is on GPIO19 instead of the default GPIO18, which the servo uses.
- The thermistor Beta value (3950) is assumed. Calibrate against a reference thermometer.
