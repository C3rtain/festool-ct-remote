# Hardware

How the ESP32-C3 is connected to the Festool vacuum.

![Wiring diagram](sketch_hardware_connection.svg)

| File | Content |
|---|---|
| [sketch.fzz](sketch.fzz) | [Fritzing](https://fritzing.org/) project (breadboard view), edit this one |
| [sketch_hardware_connection.svg](sketch_hardware_connection.svg) | exported wiring diagram, shown above |
| [build_in_module.jpg](build_in_module.jpg) | photo of the installation in the vacuum, see [Installation](#installation-in-the-vacuum) |

## Bill of materials

| Qty | Part | Notes |
|---|---|---|
| 1 | Espressif **ESP32-C3-DevKitC-02** (ESP32-C3-WROOM-02) | other ESP32-C3 boards work as well, adapt the pins |
| 1 | **4-channel bidirectional logic level converter**, 3.3 V ↔ 5 V, BSS138 based (e.g. RCELI, compatible with SparkFun BOB-12009) | only one channel is used |
| 1 | **5 V USB power supply**, built into the vacuum, plus USB cable | powers the ESP32, see [Power supply](#power-supply) |
| 1 | connector/cable to the Festool CT-F I/M module port | drawn as a generic connector in the Fritzing sketch |
| – | jumper wires | |

## Wiring

| From | To | Signal |
|---|---|---|
| ESP32 **3V3** | level converter **LV** | 3.3 V reference (low side) |
| ESP32 **GND** | level converter **GND** (LV side) | ground |
| ESP32 **5V** | level converter **HV** | 5 V reference (high side), from the USB supply |
| ESP32 **GPIO4** | level converter **LV1** | data, 3.3 V |
| level converter **HV1** | Festool module port **data** | data, 5 V |
| level converter **GND** (HV side) | Festool module port **GND** | common ground with the vacuum |
| ESP32 **USB** | built-in USB power supply | 5 V supply |

The Fritzing part of the level converter labels the channel `TX_LV` / `TX_HV`; on the RCELI board the same pins are called `LV1` / `HV1`.

### Why a level converter?

The ESP32-C3 works with 3.3 V logic, while the vacuum's data line uses 5 V. The BSS138 converter translates in both directions, and its 10 kΩ pull-ups keep the line HIGH while idle. That matches the idle level of the original module, and the firmware sends its frames on top of it (see [Line protocol](../README.md#line-protocol)).

### Power supply

The supply pins of the Festool module port **cannot deliver enough power** for the ESP32-C3 with BLE scanning active. The ESP32 is therefore powered from a separate 5 V USB power supply built into the vacuum. Only the data line and GND are taken from the module port; the ground must be shared, otherwise the data signal has no reference.

> ⚠️ The vacuum and the built-in USB power supply run on mains voltage. Only open the vacuum if you are qualified to do so, always unplug it first, use a properly insulated power supply, and secure all mains wiring against strain and contact.

## Installation in the vacuum

<p align="center"><img src="build_in_module.jpg" alt="ESP32-C3 installed in the CT-F I/M module bay of the vacuum, with labels" width="700"></p>

The electronics sit in the bay that normally holds the Festool CT-F I/M module:

| Label in the photo | What it is |
|---|---|
| **ESP c3 in 3d-printed housing** | the ESP32-C3 board in a 3D-printed case |
| **External USB 5V** | USB cable from the 5 V USB power supply built into the vacuum |
| **Data Signal** | data wire (yellow), crimped onto the data pin of the module connector |
| **Ground Connection** | ground wire (black), connected to the GND pin of the module connector |

So the original module port is used only for the signal; the power comes from the separate USB supply (see [Power supply](#power-supply)).

## Editing the diagram

1. Open [sketch.fzz](sketch.fzz) in Fritzing. The ESP32-C3-DevKitC-02 part is a community part and is stored inside the `.fzz`, so it loads without extra downloads.
2. After changes, export the breadboard view via *File → Export → as Image → SVG* and overwrite `sketch_hardware_connection.svg`.
3. Commit both files together.
