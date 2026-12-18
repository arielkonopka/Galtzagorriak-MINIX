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
- **5V on GPIO**: not in this app yet; as root, `echo otg on > /dev/power` switches it (and `otg off`),
  see [Power and battery](power.md). Stock's warning applies: 5 V on pin 1 may damage what is connected.
- **USB-UART Bridge**: **(planned)**; for now use the console on USB.
