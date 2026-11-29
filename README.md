# festool-ct-remote

ESP32-C3 firmware that switches a **Festool CT vacuum** on and off over Bluetooth Low Energy, without the original Festool CT-F I/M remote module.

The ESP32 listens for [BTHome v2](https://bthome.io/) advertisements and translates them into the Manchester-encoded serial protocol the vacuum expects on the data line of its remote-module port. Two BLE sources are supported:

| Source | Event | Action |
|---|---|---|
| [Shelly BLU Button Tough 1](https://www.shelly.com/de/products/shelly-blu-button-tough-1-zb-black) | single click | toggle vacuum on/off |
| [makita-remote-battery](https://github.com/C3rtain/makita-remote-vac-control) sensor | tool on / tool off | vacuum on / vacuum off |

| Shelly BLU Button on the hose | ESP32-C3 in the vacuum's module bay |
|---|---|
| <img src="docs/switch.jpg" alt="Shelly BLU Button in a 3D-printed holder on the Festool suction hose" width="380"> | <img src="hardware/build_in_module.jpg" alt="ESP32-C3 installed in the CT-F I/M module bay of the vacuum, with labels" width="500"> |
| Press the button at the end of the hose to switch the vacuum on or off. | The ESP32-C3 sits where the original Festool CT-F I/M module would go and drives the vacuum's data line. |

> **Getting started:** see [docs/GETTING_STARTED.md](docs/GETTING_STARTED.md) for hardware, build, flash and configuration steps.
>
> **Hardware:** wiring diagram and bill of materials are in [hardware/README.md](hardware/README.md).

---

## How it works

```
 Shelly BLU Button ──┐
                     │  BTHome v2 (BLE advertising)
 Makita battery   ───┤
 sensor              ▼
              ┌──────────────┐  ctrl_queue  ┌───────────────┐  hw_queue  ┌──────────────┐
              │ BLE scanner  │ ───────────► │ State machine │ ─────────► │ Hardware/RMT │ ──► GPIO4 ──► vacuum data line
              │ (NimBLE)     │  CtrlEvent   │               │  HwCommand │ Manchester TX│
              └──────────────┘              └───────────────┘            └──────────────┘
```

The firmware is built from three FreeRTOS components that talk through queues:

| File | Responsibility |
|---|---|
| [main/ble_scanner.cpp](main/ble_scanner.cpp) | Passive NimBLE scan. Ignores every MAC address except the configured ones, parses BTHome v2 service data (UUID `0xFCD2`) and turns object `0x3A` (button event) into a `CtrlEvent`. A 2.5 s cooldown suppresses repeated advertisements of the same burst. |
| [main/state_machine.cpp](main/state_machine.cpp) | Sends the INIT frame 590 ms after boot (as the original module does), then keeps track of the vacuum state and maps events to `CMD_SEND_ON` / `CMD_SEND_OFF`. |
| [main/hardware_interface.cpp](main/hardware_interface.cpp) | Generates the frames using the ESP32 RMT peripheral on GPIO4 (1 µs resolution, inverted output). |
| [main/app_types.hpp](main/app_types.hpp) | Shared enums (`VacuumState`, `CtrlEvent`, `HwCommand`) and queue handles. |
| [decoder/festool_ctl/](decoder/festool_ctl/) | [sigrok](https://sigrok.org/) / PulseView protocol decoder for logic-analyzer captures of the data line. |

### Line protocol

The frame format was reverse engineered from captures of the original CT-F I/M module (see [Credits](#credits)):

- **Idle:** line HIGH
- **Sync:** 2050 µs break + 500 µs mark-after-break
- **Start bit:** Manchester `0`
- **Data:** Manchester encoded, 500 µs per half bit (1 kbit/s), **LSB first**
- **Frame end:** if the last bit leaves the line LOW, it is held LOW for another 1.5 ms before returning to idle

Frames sent by the firmware:

| Command | Frames (hex, LSB first) | Delays between frames |
|---|---|---|
| INIT (590 ms after boot) | `0x1D` (8 bit) | – |
| ON | `0x0117` power on → `0xFF23` speed full → `0x0117` power on | 284 ms, 387 ms |
| OFF | `0xAC17` power off → `0x00A0` → `0x0023` speed 0 | 288 ms, 689 ms |

`0x1D` is the same frame that [festool_ct-f_im_handler](https://github.com/Loriowar/festool_ct-f_im_handler) lists as `0x47` in its inverted, MSB-first notation.

### Supported BLE events

| Device | BTHome object `0x3A` value | Event | Used by state machine |
|---|---|---|---|
| Shelly BLU Button | `1` | `EV_CLICK_SINGLE` | yes: toggle |
| Shelly BLU Button | `2` / `3` / `4` | double / triple / long press | parsed, currently ignored |
| Makita sensor | `1` | `EV_TOOL_ON` | yes: vacuum on |
| Makita sensor | any other value | `EV_TOOL_OFF` | yes: vacuum off |

Encrypted BTHome payloads are not supported and are skipped with a warning.

## Repository layout

```
.
├── main/                 # firmware sources (ESP-IDF component "main")
├── decoder/festool_ctl/  # sigrok/PulseView decoder for the Festool data line
├── hardware/             # wiring diagram (Fritzing) and bill of materials
├── .devcontainer/        # Docker dev container based on espressif/idf
├── .vscode/              # VS Code / ESP-IDF extension settings (target esp32c3)
├── sdkconfig.defaults    # enables Bluetooth + NimBLE
└── CMakeLists.txt
```

## Known limitations

- **Power supply:** the supply pins of the Festool module port cannot deliver enough power for the ESP32-C3 while BLE scanning is active. The ESP32 is therefore powered by a separate USB power supply built into the vacuum; the module port is only used for the data line and GND.
- BLE MAC addresses are hard-coded in [main/ble_scanner.cpp](main/ble_scanner.cpp) and have to be changed for your own devices.
- The vacuum state is tracked only inside the firmware. If the vacuum is switched by other means, a Shelly click may send the "wrong" toggle once.
- The frames have been verified with one vacuum. Check them against your own unit with a logic analyzer and the included decoder before relying on them.

## Related projects

- **[makita-remote-battery](https://github.com/C3rtain/makita-remote-vac-control)**: companion firmware that detects current flowing through a Makita battery and broadcasts tool on/off events that this firmware understands.

## Credits

Two open-source projects made this firmware possible. Many thanks to their authors:

- **[Loriowar/festool_ct-f_im_handler](https://github.com/Loriowar/festool_ct-f_im_handler)**: documents the commands of the Festool CT-F I/M receiver (power-on frame, on/off sequences, timing between frames) and provides an Arduino decoder for them. The command table and the INIT frame used here are based on this work.
- **[tjob/ft-vac-control](https://github.com/tjob/ft-vac-control)**: uses the Festool Bluetooth module to switch any vacuum, and explains the physical layer of the data line (Manchester encoding, break/sync, serial traces captured with a logic analyzer). This was the starting point for understanding the line protocol and building the RMT encoder.

## License

[MIT](LICENSE) © 2026 C3rtain

*Festool is a trademark of Festool GmbH; Makita is a trademark of Makita Corporation; Shelly is a trademark of Shelly Group. This project is not affiliated with or endorsed by any of them.*
