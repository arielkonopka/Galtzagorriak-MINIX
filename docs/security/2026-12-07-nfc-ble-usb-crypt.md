# Security review 2026-12-07: NFC, BLE, USB files, SD encryption

Scope: `main` from `066b05e` (the fixes of 2026-11-23) to `e00a8c4`, 137
commits. Threat model and method: [README.md](README.md). Asked for by the
user on 2026-12-07 (the weekly runs are paused since 2026-11-24). Reviewed:

- kernel: `/dev/nfc` (`nfc_ioctl`, `hal_nfc_xfer`), `/dev/ble` and the
  CPU2 mailbox (`hal_cpu2_shci`, `c2_hci`, `c2_take`, `hal_cpu2_evt`),
  the `/dev/power` commands for CPU2 and FUS, Sub-GHz transmit by DMA,
  the iButton capture, the USB device with the HID and MTP interfaces
  (`usb.c`), the SD encryption layer (`arm/dcrypt.c`, `aes.c`), the
  partition and CSD changes of #577, the flash calls after the removal of
  the text cache (`klib.c`, `system.c`);
- MM: `exec.c`, `signal.c` (the death line in `/var/log/messages`),
  `finst.c`, `alloc.c`, `swap.c`;
- FS: the diff of `link.c`, `lock.c`, `open.c`, `pipe.c`, `stadir.c`,
  `super.c` (V3 zones of 1, 2 or 4 blocks), `write.c`;
- userland parsers of what a card or a radio sends: `src/lib/libnfc`
  (`iso_dep.c`, `t4t.c`, `aid_scan.c`), `src/lib/blescan`, `ble`,
  `blehid`, `sbctl` (`sbgatt.c`).

Not reviewed this run: `mtpd` (it has its own fuzzer in CI), `rpcd`,
`pkg`, `login` and the setuid programs, the GUI protocol, the Sub-GHz
protocol table (`sgtab`), the games. They are the next scope.

## Summary

| # | Severity | Input | Problem | Status |
|---|---|---|---|---|
| K5 | Medium | USB host | (from 2026-11-16) A host that halts the console's IN endpoint with a packet in flight stopped USB output until the cable was pulled | **fixed**: the halt and its clearing reset the "in flight" state; host test |
| N3 | Low | NFC card (or a phone playing one) | An ISO-DEP answer chained without an end kept the `nfc` app in `iso_dep_xchg` for as long as the "card" stayed | **fixed**: a chained answer over 4 KB is refused; host test |
| N4 | Low | NFC card (NDEF) | A record with a 4-byte length near 2^32 wrapped the pointer in the "cut to the message" check on the 32-bit target: up to one screen line read past the message, inside the app | **fixed**: compared as lengths; host test |
| K8 | Low | SD card (CSD v1) | (from 2026-11-16) Capacity shift by a card-supplied amount, negative for block lengths under 512 | **fixed**: block lengths other than 512, 1024, 2048 fail the init |
| M3 | Info | Local (a negative uid) | The death line indexed `sig_digits` with a negative remainder for a uid of 32768 or more (`uid_t` is a short): a wrong character in the log, no write | **fixed**: unsigned |
| N1 | Low | NFC card that does not answer | `NFCIOCXFER` waits for the answer (up to about 120 ms) inside the flipdev task without a yield: buttons and the LCD wait that long per exchange | open: bounded, far below the watchdog; a design change (interrupt-driven wait) |
| N2 | Info | Local (group nfc) | Any process of group nfc that closes `/dev/nfc` turns the field off for another one using it | open, by design for now (one NFC app at a time) |
| B1 | Info | CPU2 firmware | List pointers read from CPU2's shared RAM are followed without a range check (the walks are bounded since 2026-12-01). CPU2 is ST's signed stack and trusted | noted |
| B2 | Info | Local (group ble) | `/dev/ble` passes raw HCI and ACI commands: a member of group ble can do all the stack can (bonds, addresses). Root-only FUS and key commands go another way (`/dev/power`, `DCIOC*`) | by design |
| - | ok | `/dev/nfc` | Lengths from the caller and from the chip's FIFO checked against the buffers; busy with RFID, IR, Sub-GHz refused | clean |
| - | ok | BLE events | Lengths from CPU2 capped to the reader's buffer; `bs_hci`, `sbg_adv`, `blehid` check every offset; host tests | clean |
| - | ok | USB HID and MTP interfaces | Control data bounded by `wLength`, bulk packets by the endpoint size; random-host test | clean |
| - | ok | SD encryption | The key slot named by the card goes to CPU2, which checks it; a wrapped key that is not ours fails the unwrap (integrity); ioctls on root-only devices | clean |
| - | ok | Flash after the cache removal | Only MM calls, the radio window checked by the HAL, radio writes root-only | clean |
| - | ok | FS: V3 zone sizes from the card | Refused above 2; the layout check of F3 covers the shift | clean |

K9 (SD start held the CPU) is **closed**: the power cycle yields since
#562 (#444).

Open from earlier reports: **K4** (root on the console without a password)
is still deferred, temporarily, by the user's decision. H4 (MM and FS
privileged, root file system on the card), H6 (kernel task stacks to be
measured on the device), H7 (iButton edge storm), H9 (flash readable by
all) are unchanged; H3 still wants its device check.

## K5: halted IN endpoint

`cdc_control` now sees SET_FEATURE and CLEAR_FEATURE for the console's IN
endpoint before the library does. Both clear `tx_busy` and `last_full`:
the packet in flight is gone and no completion event will come. On
CLEAR_FEATURE the halt is cleared there and `tx_kick` sends what waits in
the ring. While halted the endpoint refuses packets and the bytes go back
to the ring (the path of #379). `tests/host/usbtest.c` models both and
checks that output goes on (it fails without the fix).

## N3, N4: libnfc

`iso_dep_xchg` gathered a chained answer for as long as the card set the
chaining bit; the bytes beyond the caller's room were dropped, but the loop
had no end. No command of ours has an answer near 4 KB, so more is a
protocol error. `t4t_ndef_summary` cut the payload with
`pay + pl > m + len`, which wraps for `pl` near 2^32 on a 32-bit CPU;
`put` then read up to the output's size past the message. Both in
`tests/nfc/t4test.c` (the second cannot wrap on a 64-bit host: the test
keeps the behaviour).

## N1: NFC waits in the flipdev task

`hal_nfc_xfer` polls the chip for the end of reception: 20 ms, then up to
the frame waiting time the caller asked for, capped at 100 ms. A kernel
task is not preempted by tasks, so the LCD and the buttons wait. A card
that never answers costs that per exchange, and only while an NFC app
runs. Recommendation: wait for the chip's interrupt line with the task
blocked, as the Sub-GHz transmit does.

## Tests

- `make -C flipper/tests/host` (usbtest with the halt case),
  `make -C flipper/tests/nfc t4test` (92 checks);
- QEMU `INIT=m2`: M2 USER PASS, flash budget unchanged;
- `make BOARD=flipper ramcheck`: kernel, MM, FS unchanged (+0 B).

Not run on the device: K5 (needs a host that halts the endpoint), K8 (needs
an SD card under 2 GB with an odd CSD), N3 and N4 (need a card emulator).
