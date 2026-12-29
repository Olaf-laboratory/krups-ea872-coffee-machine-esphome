# Krups EA872 coffee machine → Home Assistant (ESPHome)

Control a **Krups EA872** bean-to-cup coffee machine from Home Assistant with a NodeMCU (ESP8266) placed in the
middle of the internal **display panel → main board** command wire. Everything runs locally – no app, no account,
no internet connection (the machine itself has no connectivity).

> ☕ **Like it? Support the project:** [ko-fi.com/honza26255](https://ko-fi.com/honza26255) ☕ – thank you!

**Tested on:** Krups EA872, REF EA872B10/70H, display panel firmware V1.9.10. Other Krups machines with the same touch panel will very likely use the same bus.

![Home Assistant control panel](docs/dashboard.png)

## What works
* The machine works **exactly as before** from its own display – the ESP forwards every frame (≈ 3 ms delay)
* **Full drink menu like the display:** Ristretto, Espresso, Lungo, Coffee, Doppio, Americano, Cappuccino,
  Caffe Latte, Latte Macchiato, Milk Foam, Hot Water – with **strength** (1–3 beans) and **volume** (ml) or
  **size** (M / L / XL for milk drinks), the same ranges as the machine menu
* **Brew and switch off** – one button: powers the machine on from standby (even with the display dark),
  waits until the rinse/heating is done, brews the selected drink, then switches off
* **Stop** a running drink, **milk rinse**, **power on** from standby / **power off**
* **State** (Off, Ready, Rinsing, Preparing, Grinding, Tamping, Pre-brewing, Dispensing, Finishing, Done …),
  **progress %**, **dispensed ml**
* **Water and trays:** water tank empty, drip tray / grounds container missing or full
* Safety: in headless mode the ESP switches the machine off after 30 min without a command
* **Control panel for Home Assistant** in the style of the machine display – drink tiles, scroll wheels for
  strength and volume with a fixed marker in the middle, drink pictures and backgrounds

## Home Assistant entities
| Entity | Type | |
|---|---|---|
| Drink | select | 11 drinks as on the display |
| Strength | select | 1 bean / 2 beans / 3 beans |
| Size | select | M / L / XL (milk drinks) |
| Volume | number | 20–250 ml (rounded to the range and step of the drink) |
| Brew and switch off | button | power on if needed → brew → switch off |
| Brew | button | same, but leaves the machine on |
| Stop | button | cancels the running drink |
| Milk rinse | button | rinses the milk system |
| Power on / Power off | button | |
| State | text sensor | Off, Ready, Rinsing, Milk rinse, Preparing, Grinding, … Done |
| Water and trays | text sensor | OK / Fill water tank / Empty trays / both |
| Progress | sensor | % of the current step |
| Dispensed | sensor | ml |
| Headless mode | binary sensor | on while the ESP drives the board with the display dark |
| Raw command (hex) | text (config) | send any command bytes – for experiments |
| Pass-through | switch (config) | must stay **on** (otherwise the panel cannot reach the board) |
| Board/Panel frames OK, bad CRC, Commands sent | diagnostic sensors | |

> ℹ️ Verified from Home Assistant: espresso (all strengths), coffee, hot water, stop, power on/off.
> Milk drinks, Americano and Doppio use the commands captured from the display; some milk sizes are estimated
> (see [PROTOCOL.md](docs/PROTOCOL.md)).

## Roadmap
- [x] Bus, speed, frame format, CRC-16/XMODEM
- [x] ESP in the command wire, injecting commands without breaking the SEQ order
- [x] Power-on from standby + headless brewing + automatic switch-off
- [x] All drink commands (type, strength, volume, size), stop, milk rinse
- [x] State, progress %, dispensed ml, rinse
- [x] Water tank / trays messages
- [x] Control panel (dashboard) in the style of the display
- [ ] Capture the remaining milk sizes (M/XL), descaling, filter and error messages
- [ ] Waking the display itself (it reacts only to a touch)

## Opening the machine
1. **Unplug the machine from the socket** and let it cool down. Empty the water tank and the drip tray.
2. Open the bean container lid. At the two front corners of the top there is a small round **cap** –
   lift it off; underneath is a **Torx screw**. Remove both screws.
3. **Carefully unclip the whole grey front panel together with the display** (start at the top edge, go slowly –
   the display stays connected by its 6-wire cable, do not pull on it).
4. **Empty the bean container** (a vacuum cleaner helps) and remove the **3 Torx screws** inside it
   (one of them is on the grinder adjustment arm) – then the top cover can be taken off.
5. The display board is in a grey housing on the back of the panel; the 6-wire cable goes to connector **CN1**
   (see the wiring below). Reassemble in reverse order.

| 1 – caps and screws on the top | 2 – cap lifted, Torx screw |
|---|---|
| ![caps](docs/open-1-caps.jpg) | ![screw](docs/open-2-screw.jpg) |

| 3 – unclip the front panel with the display | 4 – bean container emptied, 3 Torx screws |
|---|---|
| ![front panel](docs/open-3-front-panel.jpg) | ![hopper screws](docs/open-4-hopper-screws.jpg) |

## Wiring
![wiring](docs/wiring.png)

| NodeMCU – used pins | Display board – connector CN1, pins numbered from the bottom |
|---|---|
| ![NodeMCU pins](docs/nodemcu-pins.png) | ![CN1](docs/display-board-cn1.jpg) |

The 6-wire cable between the display panel and the main board, connector **CN1** on the display board,
pins counted **from the bottom**:

| Pin | Use |
|---|---|
| 6 | 5 V → NodeMCU **VIN** – the ESP is powered from the machine |
| 5 | GND → NodeMCU **G** |
| 4 | board → panel (status) – **tap** (do not cut) → **1 kΩ** → **D1** |
| 3 | panel → board (commands) – **CUT**: panel end → **1 kΩ** → **D7**, **D8** → **1 kΩ** → board end |
| 2 | 50 Hz pulse – not needed |
| 1 | 3.3 V – not needed |

* Logic is 3.3 V – no level shifter, only 1 kΩ series resistors.
* The NodeMCU is powered from the machine: CN1 pin 6 (5 V) → **VIN**, pin 5 → **G**. It runs whenever the machine is plugged in (also in standby).
* Put connectors on both ends of the cut wire: without a running ESP the panel cannot reach the board, so you can
  re-join the wire any time and the machine is original again.
* **Flash the firmware before cutting the wire** (with D8 not connected) – the ESP must already forward the panel's frames.

## Photos
| Display board in its housing | Panel cable entering the display housing |
|---|---|
| ![display board](docs/display-board-side.jpg) | ![panel cable](docs/panel-cable.jpg) |

| Inside, top cover removed | Type label |
|---|---|
| ![inside](docs/inside-top.jpg) | ![type label](docs/type-label.jpg) |

## Protocol
Frame `02 | LEN | data | SEQ | CRC16-XMODEM`, 57600 8N1. The panel polls the board every 100 ms and the board answers
each frame with the same SEQ. Commands from the ESP replace one panel heartbeat and reuse its SEQ.
Full notes, all known commands and status bytes: **[docs/PROTOCOL.md](docs/PROTOCOL.md)**.

## Code
The firmware is **[`krups-ea872.yaml`](krups-ea872.yaml)** + **[`krups_bus.h`](krups_bus.h)**.

1. Copy both files into your `esphome/` folder (ESPHome Device Builder add-on in Home Assistant).
2. Add `wifi_ssid`, `wifi_password` and `api_encryption_key` to your ESPHome `secrets.yaml`.
3. **Install** – first time over USB (ESP disconnected from the machine), later wirelessly.
4. Wire it up as shown above, switch the machine on with its display – it must behave normally.

Example – espresso every morning at 6:30 (machine switches itself off afterwards):
```yaml
automation:
  - alias: "Morning hot water"
    triggers:
      - trigger: time
        at: "06:30:00"
    actions:
      - action: select.select_option
        target:
          entity_id: select.krups_coffee_machine_drink
        data:
          option: Espresso
      - action: select.select_option
        target:
          entity_id: select.krups_coffee_machine_strength
        data:
          option: 3 beans
      - action: number.set_value
        target:
          entity_id: number.krups_coffee_machine_volume
        data:
          value: 40
      - action: button.press
        target:
          entity_id: button.krups_coffee_machine_brew_and_switch_off
```

## Control panel (dashboard)
Files in [`dashboard/`](dashboard):

| File | |
|---|---|
| `www/krups/` | copy the folder to `/config/www/krups/` (wheel card, backgrounds, logo) |
| `coffee-view.yaml` | the control panel as a view (`/lovelace/coffee`) – paste into the raw configuration editor under `views:` |
| `tile-card.yaml` | the coffee machine tile – KRUPS logo, frame by state; opens the panel as a popup on wide screens (browser_mod), as the view on phones |

![tile states](docs/tile-states.png)

1. Install from HACS: **button-card**, **card-mod**, **layout-card** (and **browser_mod** for the popup).
2. Copy `dashboard/www/krups/` to `/config/www/krups/`.
3. Settings → Dashboards → ⋮ → Resources → add `/local/krups/krups-wheel-card.js` (JavaScript module).
4. Add the view from `coffee-view.yaml` and the tile from `tile-card.yaml`.

The panel uses the entity ids of the example firmware (`select.krups_coffee_machine_drink`, …) – if you rename the
device, search & replace `krups_coffee_machine`. **START** = *Brew and switch off*.
The wheels save the value only when you move them with a finger (or click a value).

## Troubleshooting
* **Display works but commands do nothing** – check *Pass-through* is on and the board end of the cut wire is on D8.
* **Display does nothing after wiring** – the ESP is not forwarding (not running, wrong pins): re-join the cut wire.
* **Machine cannot be switched on even by hand** – unplug it from the socket for ~20 s (resets the main board).
* **Brew does nothing** – the machine waits until it reports *Ready* (rinse/heating done, water and trays OK); check *Water and trays*.
* **Many bad-CRC board frames** – D1 is a software UART; keep other software UARTs out of the firmware.
* **The machine beeps twice / does not start** – a damaged ESP input loads a data line. On the author's board a burnt **D6** caused exactly this – the status line was moved to **D1**. Disconnect the data wires one by one to find it.

## ⚠️ Safety & disclaimer
* The machine runs on mains voltage and contains a heater and a pump. **Unplug it from the socket** before opening it.
* Do not connect the ESP to a PC over USB while it is wired to the machine (two 5 V sources).
* The ESP sends commands to the machine. Always have a cup under the outlet before starting a drink remotely.
* Opening the appliance voids the warranty. **You do this at your own risk.**
* Not affiliated with Krups / Groupe SEB; brand names are used only to describe compatibility.

## More projects by OLAF

* [aeg-dryer-macs-esphome](https://github.com/Olaf-laboratory/aeg-dryer-macs-esphome) – AEG condenser dryer – MACS bus read-only
* [beko-freezer-panel-esphome](https://github.com/Olaf-laboratory/beko-freezer-panel-esphome) – Beko freezer – display panel sniffer + door contact
* [bosch-oven-dbus-esphome](https://github.com/Olaf-laboratory/bosch-oven-dbus-esphome) – Bosch Serie 8 oven without Home Connect – BSH D-Bus 2 decoded
* [samsung-washer-ww90ta-esphome](https://github.com/Olaf-laboratory/samsung-washer-ww90ta-esphome) – Samsung WW90TA washer – panel line sniffer
* [acer-projector-rs232-esphome](https://github.com/Olaf-laboratory/acer-projector-rs232-esphome) – Acer projector – RS232 control & lamp hours
* [viessmann-vitodens-opentherm-esphome](https://github.com/Olaf-laboratory/viessmann-vitodens-opentherm-esphome) – Viessmann Vitodens 111-W boiler – OpenTherm control (DIYLESS shield)
* [gas-meter-pulse-counter-esphome](https://github.com/Olaf-laboratory/gas-meter-pulse-counter-esphome) – Gas meter pulse counter, reading stored in flash
* [grundfos-upm3-pwm-monitor-esphome](https://github.com/Olaf-laboratory/grundfos-upm3-pwm-monitor-esphome) – Grundfos UPM3 circulation pump monitor (PWM feedback)
* [tigo-taptap-usr-dr134-home-assistant](https://github.com/Olaf-laboratory/tigo-taptap-usr-dr134-home-assistant) – Tigo optimizers read locally – USR-DR134 + TapTap
* [wattrouter-eco-usb-reader](https://github.com/Olaf-laboratory/wattrouter-eco-usb-reader) – WATTrouter ECO – USB read-only reader
* [electricity-meter-dlms-esphome](https://github.com/Olaf-laboratory/electricity-meter-dlms-esphome) – Smart electricity meter EG.D (DLMS RS485, RJ-12)
* [tapo-c200-unbrick-uart-recovery](https://github.com/Olaf-laboratory/tapo-c200-unbrick-uart-recovery) – Tapo C200 v1 unbrick – UART console + hidden Ethernet recovery
* [solax-ev-charger-solar-home-assistant](https://github.com/Olaf-laboratory/solax-ev-charger-solar-home-assistant) – SolaX X3-HAC EV charger – smart solar & off-peak charging (blueprints)
* [home-assistant-voice-pe-custom-wake-word](https://github.com/Olaf-laboratory/home-assistant-voice-pe-custom-wake-word) – Voice PE – train your own wake word (Home Assistant add-on)

## Author

**OLAF** – ☕ [ko-fi.com/honza26255](https://ko-fi.com/honza26255)

## License

MIT – see [LICENSE](LICENSE).
