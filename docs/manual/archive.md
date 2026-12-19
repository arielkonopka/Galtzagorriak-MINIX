# Files on the Flipper: the Archive app

**Archive** on the launcher is the stock firmware's file browser for the files under
`/home/flipper` (spec Phase 7). It is a window app (the launcher draws it, see
[The launcher](launcher.md)), so it looks like the other apps and takes little memory.

## Tabs

| Tab | Shows |
|---|---|
| Favourites | the files you marked, from any tab |
| Infrared | `/home/flipper/infrared/*.ir` |
| Sub-GHz | `/home/flipper/subghz/*.sub` |
| 125 kHz RFID | `/home/flipper/lfrfid/*.rfid` |
| NFC | `/home/flipper/nfc/*.nfc` |
| iButton | `/home/flipper/ibutton/*.ibtn` |
| Text | `/home/flipper/*.txt` |
| Browser | everything in `/home/flipper`; folders end in `>`, OK goes into them |

Long lists come a page (8 rows) at a time. The app reads only the page on the screen from the
folder, so a folder with hundreds of files uses no more memory than one with ten.

## A file's actions

OK on a file opens its page:

- **Open**: a `.txt` file shows its first lines. The other types open in their app: `.ir` in
  Infrared, `.sub` in Sub-GHz, `.rfid` in RFID, `.ibtn` in iButton (`.nfc`: planned). Archive
  asks the launcher (a `run` record, see [The launcher](launcher.md)); the launcher starts the
  app of `/etc/apps` with that label, as its own user, with the file as its argument. When you
  leave that app, Archive opens again (at its first page).
- **Name**: rename it on the keyboard. The type ending stays: `telebista` becomes
  `telebista.ir`. A name that is already taken is not used.
- **Favourite**: on puts the file in Favourites; off takes it out.
- **Info**: the path, the size, owner and group, the mode (`rwxr-x---` and in octal) and the time of
  the last change.
- **Permissions**: nine switches (read, write, run for the owner, the group and the others) and
  **Save**. Only the owner of a file (or root) may change it: the files that came from a PC over USB
  are Archive's own, so you can. A file that belongs to someone else (for example root's folders from
  a package) shows its mode as text and says who owns it; nothing can be changed there. A read-only card
  (after a card error) says so. Set-uid, set-gid and sticky bits are left as they were.
- **Copy to...** and **Move to...**: the folder picker (the same one the other apps use) opens at the
  file's folder; go into any folder you may enter, choose **Use this folder**, and the file is copied or
  moved there under the same name. A copy keeps the file's mode. A name that is already taken in that
  folder, or too long for it, is refused; a full or read-only card says so, and a failed copy leaves no
  half file. Folders can be neither copied nor moved yet. A moved file keeps its favourite.
- **Delete**: asks first, then removes the file (and its favourite).

## Folders

The Browser's first two rows are **+ New folder** (a name on the keyboard, made when you leave the
window with Back) and **. This folder**, which opens the page of the folder you are in: **Info**,
**Permissions**, **Name** and **Delete**. A folder is deleted only when it is empty; otherwise you get a
message and nothing is removed. `/home/flipper` itself has Info and Permissions only.

## Favourites file

`/home/flipper/favorites.txt` holds the favourites, one full path per line, like stock's
`favorites.txt`:

```
/home/flipper/infrared/Egongela_telebista.ir
/home/flipper/subghz/Garajeko_atea.sub
```

You can edit it with `mined`. A path whose file is gone stays in the list until you remove it.
