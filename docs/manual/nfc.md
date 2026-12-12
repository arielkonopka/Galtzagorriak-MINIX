# NFC

Reading, saving and emulating 13.56 MHz contactless cards (NFC): the `nfc` app, the `mfkey`
key-recovery command and the MIFARE Classic dictionary. Behaviour follows the stock Flipper
firmware (spec Phase 14).

> **Status.** The protocol layer is in the code and tested on a PC (`src/lib/libnfc`): card
> activation (ISO 14443-3A: request, anticollision, select), telling a card's type from its
> SAK, MIFARE Classic authentication, the dictionary attack and block read, and the MIFARE
> Ultralight/NTAG page reader all run against software card models. The parts that need the
> radio — reading a *real* card, emulation, the field detector — wait for the ST25R3916 driver
> (spec Phase 13), so live reading, emulation and the field detector are **(planned)** until
> that driver lands; the `nfc` **app** runs today with test cards (`nfc -L`, below). Saved-card files already work on dumps. The full `mfkey` key recovery
> (Crypto-1 nonce/LFSR recovery) is still being ported and is **(planned)**.
>
> The stock (Unleashed) protocol stacks in `src/lib/nfc` now run on the PC as well, unchanged,
> through a small adapter (#404): **ISO 14443-4A** (RATS/ATS, I-blocks, the card's "wait"
> request), **ISO 14443-4B**, **MIFARE DESFire** (version, free memory, applications and every
> file the card lets you read without a key; DESFire Light's wrapped commands too) and
> **ISO 15693 / ICODE SLIX** (UID, memory blocks, lock status, NXP signature), and stock's
> MIFARE Classic reader with known keys. On top of them, 25 of stock's **card parsers** turn a
> dump into readable text (balance, trips, card number): aime, bambu, bip, charliecard,
> clipper, csc, gallagher, hi, hid, hworld, itso, kazan, metromoney, microel, mizip, myki,
> opal, smartrider, social_moscow, troika, two_cities, umarsh, washcity, zolotaya_korona and
> zolotaya_korona_online. A parser that knows its card's keys (MiZIP and Microel derive them
> from the UID) reads the card with them. Dates are shown as day.month.year, 24 h.
>
> Part 5 (#412) adds stock's **MIFARE Ultralight / NTAG** reader (version, every page,
> signature, counter; it tries the default password only when the card allows unlimited
> tries), **FeliCa** (IDm/PMm, the FeliCa Lite-S blocks), **ST25TB / SRIX** (every block and the
> system block) and **EMV** (the payment application's label, card number, expiry, PIN tries;
> shown on screen only, never written to a file by the reader). MIFARE Ultralight C (3DES) and
> Ultralight AES authentication now use a real cipher (the AES and DES of Mbed TLS, vendored in
> `src/lib/mbedtls`, part 6 #447), so their protected pages are read once the right key is in
> your dictionary. More parsers: all_in_one, ndef (Ultralight and MIFARE
> Classic tags: URLs, text, Wi-Fi, vCards), sonicare, trt, ventra, aic, mykey, disney_infinity,
> banapass and emv, 40 in all.
>
> **ID lists are your own files.** plantain, sevppk_tk, sk_tk, szppk_so and skylanders show
> station or figure names from lists, and emv shows country and currency names; none of these
> lists is shipped (D.3). Put your own in `/home/flipper/nfc/assets/` with the names stock uses
> (`sz_id.nfc`, `sev_id.nfc`, `sk_id.nfc`, `skylanders.nfc`, `country_code.nfc`,
> `currency_code.nfc`, `aid.nfc`). Without the file the card is still shown, with a line saying
> so:
>
> ```
> No ID list found (/home/flipper/nfc/assets/skylanders.nfc), showing the raw card.
> No ID list found (/home/flipper/nfc/assets/sz_id.nfc): codes shown instead of names.
> ```
>
> Part 7 (#451) adds the **service scanner** (below), the **Type 4 Tag** NDEF reader in the app,
> and, tested on a PC, stock's Type 4 Tag and **MIFARE Plus** pollers (EV1/EV2, 2K/4K, security
> level 0–3; the SL3 sector read with your AES keys is in the vendored poller but not yet in the
> app, **(planned)**).
>
> Like the rest, all of this reaches real cards once the driver is there.

## Card files

Cards are stored as stock stores them, as a Flipper NFC device file (`*.nfc`, a text file)
under `/home/flipper/nfc`. A file stock saved loads here, and a file saved here loads on a
stock Flipper (round-trips are checked in `flipper/tests/nfc`). MIFARE Classic and
Ultralight/NTAG dumps are modelled; the common header (type, UID, ATQA, SAK) loads for any
card type. The reader accepts the older file versions too, and writes the current one.

Example — a saved transport card and an access badge:

```
/home/flipper/nfc/garraio-txartela.nfc    # garraio txartela = transport card
/home/flipper/nfc/sarbide-bbox.nfc        # sarbide = access
```

## The key dictionary (MIFARE Classic)

To read a MIFARE Classic card the reader tries keys from a dictionary, exactly as stock does.
Two files under `/home/flipper/nfc/assets`:

- `mf_classic_dict.nfc` — the system dictionary (the public keys stock itself ships; kept
  under the licensing rule D.3).
- `mf_classic_dict_user.nfc` — **your** keys, one 12-hex-digit key per line, `#` starts a
  comment. Add the keys you know for your own cards here:

```
# nire gakoak (my keys) - /home/flipper/nfc/assets/mf_classic_dict_user.nfc
A0B1C2D3E4F5
112233445566
```

The dictionary is read a line at a time and never loaded into memory whole, so a long user
dictionary costs no RAM. **(planned: the live read; the attack loop and the streamer are in the
code and tested against a software card.)**

## `mfkey` — recovering keys from a reader

When a card's key is not in any dictionary but you can present the card to a reader that knows
it, `mfkey` recovers the key from the authentication the reader does (stock's "Mfkey" / nonce
collection). It runs as an ordinary command (swappable when idle), nonce-collection files in,
keys out. The recovery itself (the Unleashed `mfkey` engine) is in the code and host-tested in
two forms: **mfkey32** (two reader authentications on one sector) from a stock-format
`.mfkey32.log`, and **static_nested** (one tag-static sector, two tag nonces with their
keystream words) from a stock nested-nonce log. Each recovers a planted key in one to two
seconds per key on the host; mfkey32 also recovers the all-`F` transport key. A recovered key
is added to your user dictionary (`mf_classic_dict_user.nfc`), skipping any key already there,
so the next read finds it; the file is appended a key at a time and never loaded whole. No keys
are shipped (D.3), and — a rule of this port — any key or password a test writes to a card is
added to the dictionary first. **(planned: the on-device nonce collection; the static-encrypted
attack, which needs a per-card candidate-key dictionary.)**

```
mfkey nonneak.txt            # nonneak = nonces; prints the recovered keys, adds them to the dictionary
```

## The `nfc` app

**NFC** on the launcher (icon `@nfc`) is a window app: the launcher draws it, so it looks and
moves like Archive and the settings. One list a screen, OK opens, Back goes up:

- **Read** — hold a card to the back of the Flipper and press OK. The app finds the card,
  tells its type (MIFARE Classic 1K/4K/Mini, Ultralight/NTAG, a bare ISO 14443-3A tag) and
  shows UID, ATQA and SAK. For a MIFARE Classic it tries the keys of your dictionaries
  (`mf_classic_dict_user.nfc` first, then `mf_classic_dict.nfc`, read a line at a time) and
  reads every sector it has a key for: **Keys found** and **Blocks read** say how far it got;
  without a dictionary it says *No key dictionary* and keeps the UID. **Save** writes the card
  to `/home/flipper/nfc/<type>_<UID>.nfc` (`_2`, `_3` … when the name is taken), the stock
  format, so Archive's NFC tab lists it.
- **Detect reader** — needs `/dev/nfc` in listen mode; until the driver comes (Phase 13) the
  screen says so.
- **Saved** — your `.nfc` files, chosen with the [folder picker](apps.md#the-folder-picker) (any folder the
  app may read, `/home/flipper/nfc` first): OK on one shows its type, UID and how much of it is
  known; **Delete** asks first, and Back from the card returns to the picker in the same folder.
  `nfc /path/card.nfc` from a console, or **Open** in Archive's NFC tab, goes straight to one card.
- **Extra actions → MIFARE Classic keys** — how many keys the system and user dictionaries hold
  (*none* when a file is missing). No keys are shipped: put your own files in
  `/home/flipper/nfc/assets/`.
- **Extra actions → Format tag** — asks first, then reads the card in the field and writes it
  blank, keeping its own UID: a MIFARE Classic gets zero data and the transport keys
  (`FFFFFFFFFFFF`, access bits `FF 07 80`), an NTAG or Ultralight an empty NDEF message and zero
  user pages (no password is set; a protected one is opened with the password dictionary first
  and stays protected). A tag that answers with SAK 00 and a 4-byte UID but has no Ultralight
  pages is taken for a CUID tag whose block 0 was spoiled: it gets a sane block 0 again. From
  the console: `nfc -F`.
- **Extra actions → Remove password** — asks first, then opens the NTAG in the field with the
  password dictionary and takes its protection off: no protected page (AUTH0 `FF`), the
  password back to `FFFFFFFF` and its answer to `0000`, as a new tag. The data stays, and so
  does the password in the dictionary. A tag that counts wrong passwords (AUTHLIM) is not
  guessed at. Writing with **Legacy** does not do this: it only sets no new password. From
  the console: `nfc -P`.
- While a Classic is read or written, a **Trying keys** window counts the dictionary keys tried
  and the sector keys found; **Back** stops the search, and what was found is used.
- From the console, `nfc -w FILE` writes a saved card with the Write settings; `-f` after it
  takes a tag answering SAK 00 as the file's Classic type.
- **Add manually** — a type (*Classic 1K* or *NTAG215*), a UID in hex (4 or 7 bytes; NTAG215
  needs 7) and a name; **Save** writes a blank card of that type with that UID.
- **Saved → a file → Edit** — changes a saved card on the Flipper, then **Save as copy** writes
  it as `NAME_e.nfc` next to the others (never over the file you opened); write it with
  **Write to card** as any saved card. The list has one row per sector (Classic) or per four
  pages (Ultralight/NTAG, from page 4); OK on a row shows its blocks or pages in hex, and OK on
  one opens the keyboard (32 hex digits a block, 8 a page; anything else is ignored). Block 0
  (the UID: use **Add manually**) and the sector trailers (keys and access bits: the Write
  settings decide about those) are shown, not edited; on NTAG21x the last five pages (locks,
  configuration, password) are left out. **Text** puts up to 48 ASCII characters into the
  data blocks from block 1 on a Classic (trailers skipped, the last block padded with spaces;
  `Kontuz! Galtzagorriak!`), or an NDEF text record on an NTAG; **Link** makes an NDEF URI
  record on an NTAG, so a link pendant is made without a phone. Back leaves without saving.
- **Scan services** — which services (applications) an ISO 14443-4 card answers to: a bank
  card, a passport, a transport card, a badge, a phone. See *The service scanner* below.

On **Read**, a card that speaks ISO 14443-4 (SAK bit 0x20) shows as *ISO14443-4A*; if it is an
NFC Forum **Type 4 Tag** (a DESFire or NTAG4xx with an NDEF application, a phone's tag emulation)
the app reads its NDEF message and shows the first record: *URI https://…*, *Text en: …*,
*MIME text/vcard*. Read only: nothing is written, no password is tried. Saving keeps the UID,
ATQA and SAK (a full Type 4 Tag file as stock writes it is **(planned)**).

## Being a card: `nfc emulate`

```
nfc emulate -f /home/flipper/nfc/etxea.nfc -t 60
```

The Flipper answers a reader as the saved NTAG or Ultralight card does: hold it against a phone or another reader and it is read (an NFC reader app shows the tag and its NDEF text). It answers READ, FAST_READ, GET_VERSION, READ_SIG, READ_CNT (counter 2), PWD_AUTH (the password and PACK from the file's configuration pages, AUTHLIM obeyed), WRITE and COMPATIBILITY_WRITE (the OTP page and the lock bytes behave as on the card; static lock bits are enforced), and HLTA. `-t SEC` stops after that many seconds, otherwise Ctrl+C stops it; it then prints how many frames came, how many password tries were right and wrong, and how many writes were made.

A reader's writes change only the copy in RAM: the file on the card is never touched, so a reader cannot spoil the saved card, and the next run starts clean again. PWD and PACK read back as zeros, as on a real tag.

What it cannot do yet: Ultralight C (3DES), MIFARE Classic, Type 4 tags, FeliCa and SLIX, the dynamic lock bytes, and counting reads in the counter. A file saved by the NFC app itself (not a stock one) has no GET_VERSION or signature in it, so a reader sees an original-Ultralight style tag that still reads and writes. If the driver cannot emulate yet, the command says `not supported by this driver yet` and nothing is changed.

## The service scanner

**Scan services** in the `nfc` app (and `nfc scan` on the command line) tells you which
services a contactless chip card offers, without reading anything from them. Hold the card to
the back of the Flipper and press OK. The app wakes the card (ISO 14443-3A, then RATS) and sends
one ISO 7816-4 **SELECT** command per AID (application identifier) from a dictionary file, one
after another, and notes each AID the card accepts. **Nothing else is sent**: no READ, no PIN,
no authentication, no payment command. SELECT changes nothing on a card; it only picks the
application a next command would go to, and there is no next command.

The result screen shows ATQA and SAK, the card's ATS, then one line per service found: its name,
with its group on the right. OK on a service tells what it is: the group's one-line description
from the dictionary (*Bank cards: what a shop terminal talks to when you tap*), the AID, and the
card's answer (*selected*, or *blocked* when the card has the application but has disabled it).
A card that is not ISO 14443-4 (a MIFARE Classic, an Ultralight) says *Not an ISO 14443-4 card*.

```
$ nfc scan -L                  # the loopback test card
UID 04517A22316E80 ATQA 4403 SAK 20
ATS 0578807002
Payments     325041592E5359532E4444463031     9000 Payment directory (PPSE)
Payments     A0000000031010                   9000 Visa credit/debit
Access       A0000006472F0001                 9000 FIDO U2F security key
Phones       D2760000850101                   9000 Type 4 Tag (NDEF)
nfc scan: 26 AIDs tried, 4 answered (/usr/share/nfc/aid_scan.nfc)
```

`nfc scan -L` scans the loopback test card (no driver needed), `nfc scan` the card on
`/dev/nfc`; `nfc scan FILE` uses another
dictionary. Up to 16 services are listed on the screen; `nfc scan` prints the count of the rest.

### The AID dictionary

The scanner reads `/home/flipper/nfc/assets/aid_scan.nfc` (on the SD card, `/ext/nfc/assets`) if
it is there, else the **example** the base package installs, `/usr/share/nfc/aid_scan.nfc`. The
file is read a line at a time and never loaded whole, so a long list costs no memory. It is a
text file:

```
# a comment
[Payments] Bank cards: what a shop terminal talks to when you tap
A0000000031010 Visa credit/debit
A0000000041010 Mastercard credit/debit

[Access] Badges and keys: doors, logins and signing
A0000006472F0001 FIDO U2F security key
```

- `[Group] description` starts a group. The description (up to 63 characters) is the
  "what is this?" line the app shows for the services of that group.
- An AID line is the AID in hex, 5 to 16 bytes, no spaces inside, then blanks, then the
  service's name (up to 27 characters shown). Upper or lower case hex.
- `#` starts a comment line. Bad lines are skipped (the scan counts them).

The example holds only public AIDs (payment schemes, ICAO e-passports, the ISO 18013-5 mobile
driving licence, Calypso, PIV, FIDO U2F, OpenPGP, SEOS, the German eGK, NFC Forum Type 4 Tag,
the Apple and Google wallet pass services), with no keys or secrets (rule D.3). **To add your own
AIDs**, copy it and edit the copy:

```
cp /usr/share/nfc/aid_scan.nfc /home/flipper/nfc/assets/aid_scan.nfc
mined /home/flipper/nfc/assets/aid_scan.nfc     # or edit it on the PC (/ext/nfc/assets)
```

DESFire transport cards (Opal, myki, ITSO and others) keep their data in 3-byte DESFire
applications that SELECT by AID cannot reach; **Read** shows those.

**On the device** the scan needs the `/dev/nfc` driver (Phase 13) like Read; until it is there
the app says *No NFC device* and `nfc scan -L` shows the flow with the test card.

**Who may use the reader.** `/dev/nfc` belongs to group `nfc` (14). The app is set-gid `nfc`,
but it opens the device only for root and the members of `nfc` (in `/etc/group`; `nobody`,
the launcher's user, is one), then drops the group; anyone else sees *Not in group nfc* on
Read. Cards set up before this version get the group at the next base install.

**Without the driver.** On the Flipper today Read says *No NFC device*: the ST25R3916 driver is
being written (Phase 13). `nfc -L` runs the app with two software cards in the field instead
(as `infrared -L`), so you can try the screens in QEMU or on the Flipper: the first Read finds a
MIFARE Classic 1K (UID A2450711, key A `FFFFFFFFFFFF` on every sector, key B in no
dictionary), the next an NTAG215, then the Classic again. To try it, put
`NFC test:nobody:@nfc:=/bin/nfc -L` in `/etc/apps` (a window app runs only from the launcher).

```
nfc -t /tmp/my.dic           # no screen: read both test cards (keys from my.dic), save,
                             # read back, Add manually; "nfc: N ok, M bad"
nfc -c                       # may I open /dev/nfc?  0 yes, 1 not in group nfc, 2 no device
```

**Memory.** The whole app, data and stack included, is about 18 KB (the AC14.3 limit is
35 KB; m2test checks it): the card being read (5.3 KB) and the keys found exist only during a
read or while a file is shown. It runs next to the launcher, which draws it; nothing stays
when you leave it. Emulation (`nfc emulate`) and the command-line `nfc read`/`nfc dict` wait for
the driver.

See also: [Sub-GHz remotes](subghz.md) for the same "your own key file, no shipped secrets"
rule on the radio side, and the development guide's
[`/dev/nfc` driver interface](../devguide/nfc-driver-interface.md).

## Writing a card

**Saved → a file → Write to card** puts a saved card onto a card in your hand. Hold the card to
the back of the Flipper, check the file's name on the screen and press **Write**. Nothing is
written before that, and a card that does not match the file (another type, another size) is
left alone: *Wrong card*. Writing needs the radio driver (Phase 13); until it is on your device
the app says so, as for Read. What it does, by card:

**MIFARE Classic.** The data blocks of the file are written one sector at a time, with a key
the card gives up to your dictionaries (the same search as Read: your `mf_classic_dict_user.nfc`
first, then `mf_classic_dict.nfc`), and every block is read back. A sector for which no key is
found is reported (*No key for a sector*) and the rest goes on. Two switches in **Extra actions →
Write settings** decide the dangerous parts, both on by default:

- **Block 0 (UID): Magic cards.** A *gen1a* magic card (the "UID changeable" ones that answer a
  special wake-up) takes the whole file with no key at all, block 0 included. A *gen2/CUID*
  card takes block 0 like any other block. A genuine card refuses block 0 and nothing is
  harmed. The app never writes a block 0 whose check byte (BCC) does not match the UID: such a
  card would not answer again. *Keep* leaves block 0 alone.
- **Sector keys: Copy.** The trailer blocks (the two keys and the access bits) are written last
  in each sector. **The keys go into your dictionary first**, then onto the card, so a card cut
  short can still be opened. A trailer is refused (*Unsafe block skipped*) when its access bits
  contradict themselves (the sector would be locked for ever) or when its key A is zero (a
  read never shows key A, so a zero means *unknown*: save the card again with the keys found).
  *Keep* leaves the card's own keys.

**NTAG and MIFARE Ultralight.** The user pages are written and read back. Never written, on
purpose: the UID pages, the lock bytes, the dynamic lock bytes and the configuration pages
(they cannot be undone). The capability container (CC, page 3) is written only on a blank card
because its bits can only be set. The file's size must match the card (an NTAG213 file does not
go onto an NTAG215).

If the card is protected by a password already, the app tries the passwords of
`/home/flipper/nfc/assets/t2t_pwd_user.nfc` (the same file as below), one by one, **unless the
card counts wrong tries** (AUTHLIM): then it asks for nothing and says *Card is protected*,
because a guess would use the card up.

### Copying a card with a password

When the copier writes an NTAG or Ultralight copy, it can give the copy a password too. In **Extra actions → Write settings → NTAG password** you choose: **Random** (the default: a new one from the hardware random generator for a card that has no password yet; a card the app opened with a password from the dictionary keeps that password, so rewriting one tag does not add a line each time), **Own** (eight hex digits you typed under *Own*; an all-equal one such as `FFFFFFFF` is refused), **Previous** (the one of the last copy), **Dictionary** (the line of `/home/flipper/nfc/assets/t2t_pwd_user.nfc` whose number you typed under *Dict. line*) or **Legacy** (no password, as stock does). Whatever is chosen is written into that dictionary file first, with a note, and only then onto the card, so a copy that was cut short can still be opened with the Flipper. The order on the card: the data, then the password and its answer, and the protection last (the first protected page is the file's, or page 4: the card then refuses writes, not reads, without the password); the app proves it by authenticating with the new password before it says *Password set*. A card with no configuration pages (the plain Ultralight) gets no password. Keep an eye on the file: it holds your secrets, and it never leaves the SD card. **New password** at the end of Write settings makes a new random password on request: it goes into the dictionary and becomes the last one, the screen shows it, and the mode switches to **Previous**, so the copies that follow all get it until you ask for another.

```
Write settings           # Extra actions -> Write settings, kept in /home/flipper/nfc/write.conf
```

*Esperimentu txiki bat:* write a saved NTAG to a blank one with **Random**, read the copy back
(Read shows its pages), then try Write again: the Flipper opens it with the line it saved.
