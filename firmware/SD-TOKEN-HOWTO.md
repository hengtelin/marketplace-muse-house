# Muse gadget setup — token, Wi-Fi, first-boot guide

One tokenless firmware; each person sets up their own unit.
Nobody needs to share their token or Wi-Fi password with anyone.

## First boot

Power the gadget on. A setup guide walks you through three steps, each
skippable:

1. **Pair with Muse** (only if a token is found — see below). Open the
   Muse app → Settings → Devices → turn on Developer mode → pick your
   gadget (`MuseGadget-XXXXXX`) and confirm on the device. If no token
   is found, the guide shows a short note and moves on.
2. **Wi-Fi** (skipped if pairing already delivered a network, or a
   saved network exists). Scan the QR code on the gadget screen with
   your phone — it joins the gadget's setup hotspot and a setup page
   should pop up. **No page? Open http://192.168.4.1 in your
   browser.** Pick your network, type its password, tap Connect.
   The screen counts down while it joins (about 40 seconds at most);
   a wrong password ends with the reason on screen and the hotspot
   back for a retry, never an endless "Joining".
   **2.4 GHz networks only** — the gadget cannot see or join 5 GHz
   (a dual-band router's 2.4 GHz name is the one to pick; it is what
   the scan list shows). After Connect the setup hotspot disappears
   while the gadget joins your network — watch the gadget screen.
   Success moves the guide on. Failure shows the reason on screen
   and the hotspot comes back with the same name and password:
   rejoin it, open http://192.168.4.1, and retry. Or tap
   **Skip — use without Wi-Fi**; it will not nag you again. You can
   start the hotspot anytime later from Settings → Wi-Fi → Wi-Fi
   setup hotspot, and Settings → Setup guide re-runs this guide
   (including the Wi-Fi step) anytime.
3. **Pick your character** — Mapupu, Chubby Mapupu, Little Girl,
   Ana Bear, or Sketchy Mapupu (scroll down in the grid for the last
   one). Double-tap a card to choose it (single tap only
   highlights; Done also works). Change it anytime in
   Settings → Character.

Re-run the guide anytime from Settings → Setup guide.

## Your Muse token (setup page, or token.txt)

The gadget needs your own maker SDK token to pair with your Muse
account. Go to **gadgets.muse.ai → Account → SDK tokens** and create
a token, then give it to the gadget either way:

**On the setup page (no card needed):** join the setup hotspot as in
step 2 above, paste the token into the optional **Muse SDK token**
field, and tap Connect. You can save the token on its own — leave the
network on "No Wi-Fi now (token only)" — or together with your Wi-Fi
network. The page confirms "Token saved" (it never shows the token
back). Check Settings → Muse → SDK token: it should say `stored ...`
plus the token's last four characters. Then pair in the Muse app.

**From the card:** save the token as **`token.txt`** in the root of
the microSD card — just the token, one line, nothing else — and put
the card in **before** powering on. It is imported at boot into the
same storage, and Settings shows the same `stored ...` plus last
four. Pair in the Muse app as in step 1 above.

Either way the token is stored on the gadget only. A token pasted on
the setup page replaces a previously stored one; a `token.txt` still
on the card re-imports at boot and would replace it again, so remove
the file if you switch to the setup page.

Notes:

- The file **stays on the card** after import. After a factory reset it
  re-imports on the next boot, so you do not need to recreate it.
- That means the card carries your token: treat the card like a
  credential. If you prefer, delete `token.txt` yourself once paired.
  If you give the gadget away, factory-reset it and remove the file.
- Do not share your token with anyone.
- A wrong file is ignored and left in place; fix it and reboot. A
  wrong paste on the setup page is rejected with the reason on the
  page and nothing is stored.
- If you insert the card after boot, reboot to import.

## Wi-Fi from the card (wifi.txt, optional)

Instead of the hotspot page, put **`wifi.txt`** in the card root:

```
YourNetworkName
YourWiFiPassword
```

Line 1 is the network name, line 2 the password (leave line 2 empty
for an open network). It imports at boot the same way as `token.txt`,
and the file stays on the card — so the card then carries your Wi-Fi
password too. Same advice: treat it like a credential, or delete the
file once set up.

## Resetting

Settings → Muse → Reset pairing forgets Wi-Fi, the app pairing, and
the SD-imported token, and restarts into the setup guide. If
`token.txt`/`wifi.txt` are still on the card, they re-import on that
boot. Unpairing from the app keeps the imported token, so re-pairing
does not need the card again. **Your character choice survives
unpairing and resetting** (it is a device preference, like the
"Wi-Fi setup done" marker, which reset also leaves alone — so after
a reset the guide's Wi-Fi step stays skipped; re-run the guide
anytime from Settings → Setup guide). Only erasing the flash
completely, or explicitly choosing a built-in character, forgets a
saved extra (SD) character.

## Extra characters from the card (/characters/, optional)

You can add your own characters without new firmware:

1. Get a `.mchar` character file (someone can export one for you;
   the sample is `sketchy_sd.mchar`, "Sketchy Mapupu (SD)" — the
   plain built-in names like `sketchy` are reserved and will be
   skipped).
2. Copy it into a **`characters`** folder on the microSD card, as
   `/characters/<id>.mchar`. The filename must match the character's
   id inside the file — if it doesn't, the file is skipped and
   Settings → Character says why.
3. Reboot with the card in. The character appears as an extra card
   after the five built-ins in Settings → Character (and in the
   setup guide). **Double-tap a card to choose it** — a single tap
   only highlights it, and the Done button works too (Done chooses
   the highlighted card; Done with nothing highlighted just keeps
   your current character and changes nothing). Scrolling the grid
   cancels a half-finished double-tap but keeps the highlight, so
   you can highlight, scroll down, and tap Done. This is true
   for the built-in characters as well.
4. Up to 8 extra characters load. Only the first 64 entries in the
   folder are looked at (in the order the card lists them, which
   is not filename order; the candidates found are then sorted by
   filename), so keep the folder small. Each file can be up to
   64 KiB. A broken file is skipped with a note; it never blocks
   boot.
5. If your chosen character's card is missing or its file breaks,
   the gadget shows Mapupu and Settings → Character names the
   missing character. Put the card back and reboot and your
   character returns. Choosing a built-in character forgets the
   saved extra character; unpairing/resetting does not (see
   Resetting above).
