# Controls (full manual mode)

Every gun operation is its own key. Nothing happens automatically: a fresh gun has a full magazine in it but an **empty chamber**, so you have to rack it before the first shot.

These are the default keys. Every one can be changed in the menu (Esc or Tab, then Settings, Controls); the menu's first screen always lists your current keys. Saved in `GameUserSettings.ini`.

| Key | What it does |
|---|---|
| W A S D | Walk |
| Shift (hold) | Jog |
| Mouse | Look |
| Left mouse | Trigger. Hold for full auto on rifles set to auto. |
| Right mouse (hold) | Aim: bring the sights up to your eye |
| R (hold) | Rack the slide (pistol) or pull the charging handle (rifle). Hold to keep it back, release to let it fly forward. If the slide is locked open, R slingshots it. |
| T | Slide stop / bolt release. Slide locked open: drops it forward. While holding R: locks the slide open. |
| Q | Drop the magazine on the ground (it stays there with its rounds) |
| G | Pull the magazine out and put it back in your belt pouch (a retention reload) |
| E | Take a magazine from the pouch and insert it |
| C (hold) | Magazine check: look at the round count |
| X (hold) | Press check: look into the chamber |
| V | Safety (pistol: safety/decocker on and off; rifle: steps the selector Safe, Auto, Semi; on the AK, Safe blocks the charging handle, so R only tugs it against the lever) |
| F | Pick up what you're looking at (a dropped magazine, a live round) |
| 1 | M9-style pistol |
| 2 | AK-style rifle |
| 3 | 1911-style pistol |
| 4 | FAL-style battle rifle |
| 5 | AR-15-style carbine |
| 6 | M16-style rifle |
| Backspace | Reset: refill pouches, fresh mag in each gun, fresh paper, fallen steel stood back up, score and shot count cleared, brass picked up |
| Esc or Tab | Pause menu and settings |
| F7 | Next time of day (dawn, morning, midday, afternoon, evening, dusk, night) |
| Shift + F7 | Let the clock run (an hour a minute) or stop it |
| F8 | Next weather (clear, partly cloudy, overcast, fog, rain, thunderstorm) |

Each gun starts with 4 full magazines in the pouch plus one in the gun.

## Scoring monitor

There is no score on screen. A scoring monitor stands on the bench to your right: glance down at it. It shows the last paper target you hit with every hole numbered (the newest in red), the ring and X of each shot, group size in cm and MOA, where the group sits, total shots, hits and misses, the split between shots, which steel is standing or down, and a list of the last shots.

## Assisted mode

Settings, Gameplay, Controls mode: Assisted. Then **E** does the whole reload: the old magazine comes out (dropped if empty; kept in the pouch or dropped if it still has rounds, your choice), a fresh one goes in, and a locked-open slide or bolt is dropped. Racking the first round in, clearing jams, the safety and the checks stay manual.

## Common sequences

- **First shot:** R (tap) to chamber a round, then Left mouse.
- **Empty reload, pistol:** the slide locks back on the last shot. Q (drop empty), E (new mag), T (slide stop) or R (slingshot).
- **Tactical reload:** G (stow the partial mag), E (fresh mag). The partial mag goes to the back of the pouch.
- **Unload:** Q, then hold R to eject the round from the chamber.
- **Malfunction:** tap-rack is E (make sure the mag is seated) then R. Malfunctions are switched off until they are tuned.

## Debug views (open the console with the ` key)

- `holdover.DebugGun 1`: the gun's state on screen (chamber, mag count, slide).
- `holdover.DebugBullets 1`: draws each bullet's path.
- `holdover.DebugShots 1`: score and distance for each paper hit, and the momentum each steel hit gave the plate.
- `holdover.FlashVariant 0/1/2`: force the muzzle flash kind (faint, normal, with a fireball); `-1` is the normal random mix.
- `holdover.FlashFreeze 1`: hold the muzzle flash on screen to look at it.
- `holdover.Gun 0-4`: switch guns (same as keys 1 to 5).
- `holdover.TestShots 2`: fires every gun and saves pictures of the flash kinds, the case leaving the port in slow motion and the smoke to `Saved/Screenshots/test/fire_*.png`, then quits (`3` = only the M9 and AK).
- `holdover.TargetShots 1`: shoots every steel target and the 10 m paper with test bullets, photographs the steel swinging and falling, the scoring monitor, and everything again after a reset, into `Saved/Screenshots/targets` with a `report.txt`, then quits (`2` = stays).
