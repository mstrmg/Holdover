# Time of day, weather and the sounds of the woods

Asked for by Miles on 2026-12-02: "wind in the trees, birds, distant ambience, and a day/night or weather option", detailed and realistic.

The code is in `Holdover/Source/Holdover/Environment/`:

| File | What it does |
|---|---|
| `HoldoverEnvironment` | The clock, the weather, the sun, moon, sky light, fog, eye adaptation and colour through the day; the shared wind; lightning; the keys and console commands; the check pictures and recordings. Spawned by the game mode in every range. |
| `HoldoverAmbience` | Every sound of the place: wind, birds, insects, small animals, rain, thunder and the distance. |
| `HoldoverWeatherFX` | What the weather adds around you: the cloud dome with stars, rain, water dripping off the shelter roof, leaves torn off in gusts, fireflies. |

Everything works without its assets: with none of them you still get the moving sun, the light, the fog and the wind; each missing material or sound just leaves that part out (the log says what is missing).

## Using it

| Key | What it does |
|---|---|
| F7 | Next time of day: dawn (5:30), morning (9:30, or the range's own tuned look if its sun is a morning sun), midday, afternoon, evening, dusk, night |
| Shift + F7 | Let the clock run (60 x real time: an hour a minute); press again to stop it |
| F8 | Next weather: clear, partly cloudy, overcast, fog, rain, thunderstorm |

Console (the ` key): `holdover.Time 18.5` (hours), `holdover.Weather 4` (0 clear .. 5 storm), `holdover.TimeSpeed 120` (x real time, 0 stops).
Changes slide over a few seconds instead of jumping. The last choice is kept for the next launch.

For the settings menu (PR #68): `AHoldoverEnvironment::Get(World)` then `SetTimeOfDay(Hours, BlendSeconds)`, `SetWeather(Kind, BlendSeconds)`, `SetTimeSpeed(X)`; `TimeName()`/`WeatherName()` give the labels. The ambience follows the menu's Ambience volume.

## What happens through a day

- The sun follows the real sun of 15 July in New Jersey (40.3 N), clock one hour ahead of sun time (summer time). Sunrise about 5:40, sunset about 20:25. The game starts at the time whose sun matches the range's own tuned light. The woods range's tuned sun stands almost overhead, higher than the real July sun ever gets there, so it starts at midday (13:00) with exactly that look.
- Light: the sun's strength and colour follow its height and the air it shines through (deep orange at the horizon); the sky light follows; the fog thickens and cools toward dawn and lifts by mid-morning; at dusk the haze goes blue-grey.
- Night: a full moon (it rises as the sun sets), stars and the Milky Way where the sky is clear, the faint orange glow of towns under clouds. Your eyes adapt further down than in the day, colours fade and go slightly blue, the way they do in moonlight.
- Temperature and humidity follow the day (cool damp dawn, hot afternoon) and feed the bullet's air through the ballistics thread's atmosphere.
- Wind: calm at dawn, picking up through the day, dropping at dusk. It is the same wind that pushes the bullets (the ballistics thread's shared wind), with gusts that travel across the range: you hear a gust coming through the trees upwind before it reaches you, then see it in the plants.

## Weather

| Weather | Look | Sound |
|---|---|---|
| Clear | A few fair-weather clouds and their shadows drifting over the woods | Birds, insects, light wind |
| Partly cloudy | Heaped clouds; the sun goes in and out as their shadows pass | Breezier |
| Overcast | A grey, even sky, soft light, no shadows to speak of, a little hazier | Quieter birds |
| Fog | Thick ground fog among the trees, still air, everything dripping | Muffled, few birds |
| Rain | Dark sky, rain streaks around you, water dripping off the shelter roof, the ground darkens and puddles fill in the worn lane, rings on the puddles | Rain on the leaves, drumming on the roof when you stand under it, drips long after it stops |
| Thunderstorm | Darker, heavy rain, strong gusting wind tearing leaves off, lightning flickering in the clouds and lighting up the woods | Thunder arriving as many seconds after the flash as the strike is far away (3 s per km) |

The ground takes about a minute and a half of rain to soak and several minutes of sun and wind to dry again.

## Sounds

- **Wind**: a bed for the whole wood that swells with the gust above you, plus six trees around you each rustling with the gust at their own spot, so a gust moves through them; a gust's roar ahead of it; creaking trunks in strong wind.
- **Birds** (eastern US summer woods): wood thrush, red-eyed vireo, cardinal, Carolina wren, chickadee, towhee, eastern wood-pewee, mourning dove, blue jay, crow, barred owl and whip-poor-will at night, a woodpecker drumming. Each bird holds a territory and sings in bouts from a perch, more at dawn (the dawn chorus) and dusk. Gunfire silences them (the shy ones longest), flushes a few with a clatter of wings, and the bold ones scold.
- **Insects**: cicadas swelling in the afternoon heat; tree crickets, katydids and ground crickets from dusk; a fly passing your ear; a mosquito at dusk.
- **Small life**: a squirrel scuttling through the leaf litter.
- **Distance**: a highway far off (clearer at night), a light plane crossing, another range's shots, a dog.
- Sounds placed in the world use a soft forest echo.

## Building the assets (on Miles's PC)

In order (Unreal Editor closed):

1. Textures: `python -I tools/fx/gen_env_textures.py` (Blender's Python works) writes `art/environment/textures/`.
2. Recordings: `python tools/audio/fetch_freesound.py get` downloads the CC0 recordings listed in `tools/audio/ambience_recordings.json` to `art/audio_src/freesound/`, then `blender -b --factory-startup --python tools/audio/decode_mp3_blender.py` decodes them.
3. Sounds: `python -I tools/audio/make_ambience_audio.py` builds the wind, rain, thunder, distance and insect sounds and cuts the recordings into `art/audio/ambience/<Set>/`.
4. (Give `-script` a path with forward slashes: with backslashes Unreal reads `\t` in `\tools` as a tab.) `UnrealEditor-Cmd.exe Holdover.uproject -run=pythonscript -script=".../tools/unreal/make_environment_assets.py" -unattended -nop4 -nosplash -NullRHI` makes the parameter collection, the materials and imports the textures and sounds.
5. `... -script=".../tools/unreal/make_woods_materials.py" ...` again, so the ground and timber get wet and the small plants sway.

## Checking it

`holdover.EnvShots 2` (or start the game with `-ExecCmds="holdover.EnvShots 2"`) goes through 11 times and weathers, takes three pictures of each (down the lane, the sky over the lane, into the forest) in `Saved/Screenshots/env/`, records a short stretch of the sound of each (with three test shots in the dawn one, to hear the birds go quiet), and quits. The recordings are made even when the game window is behind another (the engine normally mutes it then).

## Tuning

All in `Config/DefaultGame.ini`, `[/Script/Holdover.HoldoverEnvironment]`, `[/Script/Holdover.HoldoverAmbience]` and `[/Script/Holdover.HoldoverWeatherFX]`:
start time and weather, time speed, latitude and day, moon brightness, how far your eyes adapt at night, night colour, night sky boost, dawn and dusk white balance and colour, cloud brightness, wetting and drying times, tree and plant sway, the six weather looks, the volume of each sound group, forest echo, number of birds and rustling trees, how often distant events happen, the bird species table (when each sings, how often, how far, how shy), falling leaves, fireflies, rain brightness.
In the materials: `M_SkyDome` (cloud height, size, star brightness), `M_CloudShadow` (shadow strength), `MI_Rain*` (streak density and speed), `M_WoodsFoliage` (sway frequency and distance), `M_WoodsGround` (how dark wet ground gets).

## Not known yet (checked on the first PC run)

- Whether the Megaplant trees sway: they use the engine's experimental Dynamic Wind. The game drives it by name and logs what it finds (`[Holdover] Dynamic Wind`). The small plants sway either way.
- The levels of the built sounds against each other and against the guns.
