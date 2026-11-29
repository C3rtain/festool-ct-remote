# Getting started

This guide takes you from a fresh clone to a vacuum that reacts to a Shelly BLU Button and, if you have one, to the [makita-remote-battery](https://github.com/C3rtain/makita-remote-vac-control) sensor.

## 1. What you need

**Hardware**

- ESP32-C3 board with USB, e.g. Espressif ESP32-C3-DevKitC-02
- 4-channel bidirectional logic level converter 3.3 V ↔ 5 V (BSS138 based)
- Festool CT vacuum with a port for the CT-F I/M remote module
- USB power supply (5 V) built into the vacuum to power the ESP32 (see [Power supply](#power-supply))
- [Shelly BLU Button Tough 1](https://www.shelly.com/de/products/shelly-blu-button-tough-1-zb-black) (BTHome, **encryption disabled**) and/or the makita-remote-battery sensor
- Optional but recommended: a logic analyzer plus [PulseView](https://sigrok.org/wiki/PulseView) to check the signal

**Software**, one of:

- [ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/latest/esp32c3/get-started/index.html) installed locally (developed with v6.1), or
- Docker + VS Code with the *Dev Containers* extension (uses the included [.devcontainer](../.devcontainer/)), or
- VS Code with the [ESP-IDF extension](https://marketplace.visualstudio.com/items?itemName=espressif.esp-idf-extension)

## 2. Wiring

The firmware drives the vacuum's data line from **GPIO4** (see `FESTOOL_TX_PIN` in [main/hardware_interface.cpp](../main/hardware_interface.cpp)).

![Wiring diagram](../hardware/sketch_hardware_connection.svg)

| From | To |
|---|---|
| ESP32 3V3 / GND / 5V | level converter LV / GND / HV |
| ESP32 GPIO4 | level converter LV1 |
| level converter HV1 | vacuum module port **data** |
| level converter GND (HV side) | vacuum module port **GND** |
| ESP32 USB | built-in USB power supply, **not** the module port supply pins |

Bill of materials, details, the Fritzing project and a photo of the installation in the vacuum's module bay: [hardware/README.md](../hardware/README.md).

- The RMT channel uses `invert_out = 1`, so GPIO4 already has the levels of the real line: it idles **HIGH**, as the original module does. No extra inverting stage is needed.
- The level converter translates between the ESP32's 3.3 V logic and the vacuum's 5 V data line.
### Power supply

The supply pins of the Festool module port do **not** deliver enough power for the ESP32-C3 with BLE scanning active, so they cannot be used to power the board.

Instead, a small **5 V USB power supply is built into the vacuum** and powers the ESP32 board through its USB port. Only the data line and GND are connected to the module port; GND is shared so the data signal has a common reference.

> ⚠️ The vacuum and the built-in USB power supply run on mains voltage. Only open the vacuum if you are qualified to do so, always unplug it first, use a properly insulated power supply, and secure all mains wiring against strain and contact.

## 3. Get the code

```bash
git clone https://github.com/C3rtain/festool-ct-remote.git
cd festool-ct-remote
```

**With the dev container:** open the folder in VS Code and choose *Reopen in Container*. The container passes `/dev/ttyACM0` through for flashing. If your board shows up under a different device, change `runArgs` in [.devcontainer/devcontainer.json](../.devcontainer/devcontainer.json).

**With a local ESP-IDF:** source the environment first:

```bash
. $HOME/esp/esp-idf/export.sh   # adjust to your install path
```

## 4. Configure your BLE devices

The scanner only accepts advertisements from known MAC addresses. Change them in [main/ble_scanner.cpp](../main/ble_scanner.cpp):

```cpp
static const char *BLE_MAC_SHELLY_BTN = "F8:44:77:42:ef:88";   // your Shelly BLU Button
static const char *BLE_MAC_MAKITA_BAT = "10:00:3b:b1:3b:e2";   // your makita-remote-battery ESP32
```

How to find the addresses:

- **Shelly BLU Button:** shown in the Shelly app, or scan with a BLE app such as *nRF Connect* while pressing the button. Make sure BTHome encryption is **off**, because encrypted payloads are ignored.
- **makita-remote-battery:** scan with *nRF Connect* while the sensor is advertising (i.e. right after the tool starts or stops). The advertised address is the ESP32's Bluetooth MAC, which on the ESP32-C3 is by default the base MAC (`esptool.py read_mac`) **+ 2**.

Case does not matter, the comparison is case-insensitive.

## 5. Build and flash

```bash
idf.py set-target esp32c3     # only once, creates sdkconfig from sdkconfig.defaults
idf.py build
idf.py -p /dev/ttyACM0 flash monitor
```

Exit the monitor with `Ctrl+]`.

## 6. Check that it works

After a reset the monitor should show something like:

```
I (...) STATE_MACHINE: Starting 590ms boot sequence...
I (...) HARDWARE: RMT Transmitter initialized on GPIO 4.
I (...) BLE_SCANNER: BLE Host Task started.
I (...) BLE_SCANNER: Scanner running...
I (...) HARDWARE: Sending INIT sequence (0x1D)...
W (...) STATE_MACHINE: Boot sequence complete. Vacuum is READY (State: OFF).
```

Press the Shelly button once:

```
I (...) BLE_SCANNER: -> BTHome Paket von f8:44:77:42:ef:88 | Hex: [...]
I (...) BLE_SCANNER: Parsed: Shelly SINGLE CLICK
I (...) HARDWARE: Vacuum ON command sent.
I (...) HARDWARE: Sending ON sequences...
```

Press it again to switch the vacuum off. With the Makita sensor you will see `Parsed: Makita TOOL ON` / `TOOL OFF` instead.

## 7. Optional: check the signal with PulseView

The repository includes a sigrok protocol decoder for the Festool data line.

1. Copy the decoder into your sigrok decoder folder:
   ```bash
   mkdir -p ~/.local/share/libsigrokdecode/decoders
   cp -r decoder/festool_ctl ~/.local/share/libsigrokdecode/decoders/
   ```
2. Restart PulseView, capture GPIO4 (or the original module's data line) at ≥ 100 kHz.
3. Add the decoder **"Festool CT-F"** and assign the data channel. Use the `invert` option if you probe behind an inverting stage.

The decoder annotates break, sync/start bit, single bits and the decoded value, so you can compare the ESP32 output with a capture of the original module.

## Troubleshooting

| Symptom | Things to check |
|---|---|
| No `BTHome Paket` lines | Wrong MAC in `ble_scanner.cpp`; device not advertising; Shelly encryption enabled (`Payload is encrypted!` warning). |
| Button only works every few seconds | Expected: the 2.5 s `BURST_COOLDOWN_MS` drops repeated advertisements. |
| Frames are sent but the vacuum does not react | Check wiring/level shifting and the INIT frame after power-on; compare with a capture of the original module. |
| `idf.py build` fails with missing NimBLE headers | Run `idf.py set-target esp32c3` (or `idf.py fullclean`) so `sdkconfig.defaults` is applied. |
| Flashing fails inside the container | The board is not `/dev/ttyACM0`, or your user lacks permission for the device. |

## Next steps

- Use the unused Shelly events (double, triple, long press) in [main/state_machine.cpp](../main/state_machine.cpp), e.g. for a different suction level (`0xFF23` carries the speed byte).
- Build the [makita-remote-battery](https://github.com/C3rtain/makita-remote-vac-control) sensor to start the vacuum automatically with your cordless tools.
