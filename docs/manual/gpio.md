# The GPIO header: the GPIO app

**GPIO** on the launcher shows the eight header pins (PA7, PA6, PA4, PB3, PB2, PC3, PC1, PC0,
with their pin numbers) as the `gpio` command does, through `/dev/gpio`.

- Each row is a pin with its level (`=0`, `=1`). Left and Right choose its mode: Out 0, Out 1,
  In, In up, In down, Off. The change is made at once and the levels are read again.
  The kernel keeps no mode to read back, so a pin shows `-` until you set it here; it stays as
  set after the app ends.
- **Read the levels** reads them again.
- **Sensor readout**: an AM2301 (DHT21, DHT22) temperature and humidity sensor. Choose the pin of
  its data wire (2 by default) with Left and Right, then **Show readout**: the temperature and
  humidity about every 3 s (`dht -w`), until Back. Wiring: [devices.md](devices.md). A DS18B20
  thermometer on pin 17 is read in the iButton app instead (Read, then Show readout).
- **Pin scan**: finds the JTAG or SWD signals among unmarked pads; see below.
- **5V on GPIO**: not in this app yet; as root, `echo otg on > /dev/power` switches it (and `otg off`),
  see [Power and battery](power.md). Stock's warning applies: 5 V on pin 1 may damage what is connected.
- **USB-UART**: a bridge, **(planned)**; for now use the console on USB.
- **SPI flash chips** (25xx, such as PC BIOS chips): pins 2 MOSI, 3 MISO, 4 CS, 5 SCK, 9 3.3 V,
  8 GND; the chip's WP and HOLD go to 3.3 V. **3.3 V chips only:** a 1.8 V chip needs an adapter.
  The `spiflash` command dumps, programs and verifies them; see [spiflash.md](spiflash.md).
  While a program holds it, pins 2 to 5 cannot be set here.

## Pin scan: finding JTAG or SWD on unknown pads

A board has a few bare pads and you do not know which is which. The pin scan tries every order of
the signals on the header pins until a chip answers with its ID code. It finds **JTAG** (TCK, TMS,
TDO, and TDI when it can) and ARM's **SWD** (SWCLK, SWDIO). It cannot find a serial console (UART),
and many boards have neither: factory test pads often are something else.

**Before wiring.** The Flipper's pins drive 3.3 V, and you do this at your own risk:

1. **Find ground.** With the device off and a meter on continuity, the pad that beeps to a metal
   shield, a connector shell or the battery's minus is GND. Wire it to header pin 8, 11 or 18.
2. **Find the voltage.** With the device powered and on, measure each pad against GND. The pad that
   sits steadily at the supply voltage may be the power pad: **do not wire it**. If any pad shows
   more than 3.3 V, stop. On a 1.8 V board the Flipper would drive too high and may not hear the
   answer: use a level shifter.
3. **A resistor in every signal wire**, 330 ohm to 1 kohm. It limits the current if a wire is on the
   wrong pad.
4. Do not connect the Flipper's 3.3 V (pin 9) or 5 V (pin 1) to a device that has its own power.

Wire the remaining pads to any of pins 2, 3, 4, 5, 6, 7, 15, 16, power the device, then open
**GPIO > Pin scan**. Switch off the pins you did not wire and press **Start scan**. Nothing is driven
before that; only the chosen pins are touched, and they are off (high impedance) afterwards. Back
stops a scan. All eight pins take a few seconds.

The same from the console: `jtag`, or `jtag 2 3 4 5` for the wired pins only.

The answer is for example:

    TCK 2 TMS 3 TDO 4
    TDI 5, chain of 1
    ID 4BA00477 mfr 23B

The numbers are header pins. `ID` is the chip's IDCODE and `mfr` its maker's JEDEC code (23B ARM,
020 STMicroelectronics, 049 Xilinx, 06E Altera, 01F Atmel). "TDI not found" means TDI is not among
the wired pins or the chip does not pass it through. **Nothing answered** can mean a wrong ground, a
chip with no JTAG or SWD (or with it switched off), a pad left out, a reset line held low, or a
voltage too low for the Flipper to read. A scan only reads ID codes and, to find TDI, selects
BYPASS; it writes nothing to the chip.
