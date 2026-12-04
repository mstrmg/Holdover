# Ballistics

How bullets fly in Holdover, where the numbers come from, and how to check them.

## What a bullet does

Every bullet is a small simulated object, stepped 240 times a second and traced against the world (no hitscan). Each step:

- **Drag** from the standard G1 (pistol bullets) or G7 (boat-tail rifle bullets) drag curve, which changes with speed: bullets slow fastest just above the speed of sound. Scaled by the load's ballistic coefficient and today's real air density.
- **Air** comes from temperature, humidity, air pressure and the range's altitude. Hot, humid, high air is thinner: bullets keep their speed and drop less. The speed of sound changes with temperature too.
- **Wind** pushes the bullet because drag works on its speed through the moving air. The wind is different along the lane and changes over time (see below).
- **Gravity**, and the **Coriolis effect** of the turning Earth (tiny at these distances).
- **Spin drift**: a spinning bullet slowly slides the way it spins: right with right-hand rifling, left with the 1911's left-hand rifling (Litz's formula).
- **Aerodynamic jump**: a crosswind at the muzzle tips a spinning bullet slightly up or down.
- **Stability**: Miller's rule says whether the rifling spins the bullet fast enough. Too slow and it tumbles ("keyholes"), slows fast and scatters. Marginal and it loses a little efficiency.
- **Muzzle velocity** for each shot comes from the load, the gun's barrel length, the powder temperature (hot ammo is faster) and a random shot-to-shot spread, which makes far groups taller than they are wide.
- **Dispersion** adds the gun's own accuracy and the ammo's.
- **Zero**: each gun's sights are regulated for its default load at its zero distance on a standard day (15 C, sea level). The sights stay put afterwards, so on a hot day or with a different load the point of impact moves a little, as it does on a real gun.

## When it hits something

- **Targets** (paper, steel, poppers) decide for themselves through `IHoldoverBulletReceiver`; they get speed, energy, momentum, angle and time of flight.
- **Ricochets**: below a surface's critical angle the bullet may glance off, slower, tumbling, at a random sideways angle. Rock and concrete about 20 degrees, steel 25, gravel 12, dirt 7, grass 6, wood 4. Slow pistol bullets glance more readily than fast rifle bullets; hollow points tend to break up instead.
- **Wood** is penetrated with real speed loss (Poncelet's model, pine strength about 28 MPa): a 9 mm goes about 15 cm into pine, so it goes through a target post but stops in a trunk; rifle bullets can exit thin trees, turned and tumbling.
- Dirt, rock and ground stop bullets.
- Every contact (entry, exit, ricochet, stop) is broadcast on `UHoldoverBallisticsSubsystem::OnBulletImpact` for holes, dust, sparks and sounds.

## Wind

`UHoldoverAtmosphereSubsystem` is the only wind in the game: bullets, trees, grass, the range flags and wind sounds all read it.

- Mean speed and direction from the weather, blended smoothly when it changes.
- Gusts and lulls are a pattern tens of metres across, carried downwind at the wind's speed, so a gust moves through the far trees before it reaches you, and the 100 m plate can sit in a gust while you are in a lull.
- The direction wanders slowly.
- Calmer near the ground, and in the woods lane the trees take about half the wind off at head height; the tree tops get more.
- **Wind flags** stand beside the 25, 50, 100 and 150 m signs. Shooters' rule of thumb: the flag's angle from the pole in degrees, divided by 4, is the wind in mph (a flag standing straight out is about 15 mph, 6.7 m/s).

Default woods weather: 24 C, 65% humidity, 1016 hPa, 250 m altitude, wind 3 m/s in the open from the west-southwest (from your left), about half that in the lane.

## The guns (default loads, default weather)

Drop is below the line of sight, in cm. Drift is for a steady 2 m/s wind from the left plus spin drift. Speed in m/s, time of flight in seconds. From `tools/ballistics/check_ballistics.cpp`; the game prints the same table with `holdover.BallisticsTable`.

```
M9 9mm 124 FMJ: 361 m/s, Sg 12.27, zero 25 m (air 1.148)
     m   drop cm  drift cm  m/s   tof
    10     -0.1      0.1   353  0.028
    25      0.0      0.7   342  0.071
    50     -4.0      2.8   327  0.146
    75    -13.8      6.0   314  0.224
   100    -29.8     10.5   303  0.305
   150    -82.2     22.9   285  0.476

1911 .45 230 FMJ: 256 m/s, Sg 8.76, zero 25 m (air 1.148)
     m   drop cm  drift cm  m/s   tof
    10      0.4      0.1   253  0.039
    25      0.0      0.7   250  0.099
    50     -8.5      2.5   245  0.200
    75    -27.2      5.4   240  0.303
   100    -56.5      9.5   235  0.408
   150   -148.8     21.0   226  0.625

AK 7.62x39 123 FMJ: 717 m/s, Sg 3.22, zero 50 m (air 1.148)
     m   drop cm  drift cm  m/s   tof
    10     -4.0      0.0   707  0.014
    25     -2.1      0.2   692  0.035
    50      0.0      0.6   669  0.072
    75      0.7      1.4   645  0.110
   100      0.0      2.5   623  0.150
   150     -6.3      5.7   578  0.233

FAL 7.62x51 147 FMJ: 833 m/s, Sg 1.97, zero 100 m (air 1.148)
     m   drop cm  drift cm  m/s   tof
    10     -4.7      0.0   826  0.012
    25     -3.1      0.1   815  0.030
    50     -1.1      0.3   797  0.061
    75     -0.0      0.7   779  0.093
   100      0.0      1.3   762  0.126
   150     -3.1      3.0   727  0.193

AR 5.56 55 FMJBT 16in: 958 m/s, Sg 4.05, zero 50 m (air 1.148)
     m   drop cm  drift cm  m/s   tof
    10     -5.1      0.0   945  0.011
    25     -2.9      0.1   926  0.027
    50      0.0      0.4   894  0.054
    75      2.2      1.0   863  0.082
   100      3.5      1.8   832  0.112
   150      3.5      4.2   773  0.174

M16 5.56 62 M855 20in: 947 m/s, Sg 2.65, zero 50 m (air 1.148)
     m   drop cm  drift cm  m/s   tof
    10     -4.3      0.0   936  0.011
    25     -2.4      0.1   921  0.027
    50      0.0      0.4   896  0.054
    75      1.7      0.8   871  0.083
   100      2.5      1.4   846  0.112
   150      1.7      3.3   798  0.173
```

So the near plates are point-and-shoot, the 100 and 150 m plates are not: with the 25 m pistol zero you hold about 30 cm high at 100 m with the M9 and over half a metre with the 1911, the slow .45 takes over half a second to get to 150 m, and the wind moves pistol bullets far more than rifle bullets.

## Ammo library

`Ballistics/HoldoverAmmo.cpp`: generic real loads, no brands. Ballistic coefficients from bullet makers' published values (Sierra, Hornady, Litz's measured G7 values), velocities from published load data and barrel-length tests.

| Id | Load | BC | Velocity (barrel) |
|---|---|---|---|
| 9x19_115_FMJ | 9 mm 115 gr FMJ | G1 0.125 | 350 m/s (4 in) |
| 9x19_124_FMJ | 9 mm 124 gr FMJ (NATO), M9 default | G1 0.150 | 360 m/s (4.9 in) |
| 9x19_147_JHP | 9 mm 147 gr hollow point, subsonic | G1 0.165 | 300 m/s (4 in) |
| 45ACP_230_FMJ | .45 230 gr ball, 1911 default | G1 0.170 | 255 m/s (5 in) |
| 45ACP_185_JHP | .45 185 gr hollow point | G1 0.142 | 300 m/s (5 in) |
| 556x45_55_FMJBT | 5.56 55 gr (M193 type), AR default | G7 0.121 | 990 m/s (20 in) |
| 556x45_62_M855 | 5.56 62 gr steel core (M855 type), M16 default | G7 0.151 | 945 m/s (20 in) |
| 556x45_77_OTM | 5.56 77 gr match | G7 0.186 | 838 m/s (18 in) |
| 762x39_123_FMJ | 7.62x39 123 gr (M43 type), AK default | G7 0.138 | 715 m/s (16.3 in) |
| 762x39_154_SP | 7.62x39 154 gr soft point | G1 0.290 | 625 m/s (16.3 in) |
| 762x51_147_FMJBT | 7.62x51 147 gr (M80 type), FAL default | G7 0.200 | 838 m/s (22 in) |
| 762x51_175_OTM | 7.62x51 175 gr match (M118LR type) | G7 0.243 | 786 m/s (22 in) |
| 762x51_168_OTM | 7.62x51 168 gr match | G7 0.218 | 808 m/s (22 in) |

Guns: M9 4.9 in 1:10 RH; 1911 5 in 1:16 **LH**; AK 16.3 in 1:9.45 RH; FAL 21 in 1:12 RH; AR carbine 16 in 1:7 RH; M16 20 in 1:7 RH.

## Checking it

- Outside Unreal: `g++ -O2 -std=c++17 -IHoldover/Source/Holdover/Ballistics tools/ballistics/check_ballistics.cpp -o check && ./check`. It flies reference bullets with published trajectories (.308 175 gr, 5.56 55 gr) and the game's guns. The 5.56 55 gr speeds match Hornady's published table to within 2-3% (Hornady uses slightly thinner standard air).
- In the game console (` key): `holdover.BallisticsTable`, `holdover.Wind 4 270 0.5` (m/s, from-direction, gustiness), `holdover.Air 35 30 1005` (C, %, hPa) (both hold a test weather that the weather system can't change until `holdover.Wind off` or `holdover.Air off`), `holdover.DebugWind 1` (wind arrows: red gusts, blue lulls), `holdover.DebugBullets 1` (paths: orange flying, yellow tumbling, purple after a ricochet), `holdover.DebugShots 1` (speed, energy and time at every contact).

## Who sets the air

The weather thread's system owns the weather: it calls `SetWeather` with temperature, humidity, pressure and wind, and sets the site's compass heading (from the sun) and latitude. The range only sets the ground height, the canopy shelter and canopy height, and leaves the heading alone unless `bSetCompassHeading` is ticked on the range. The console test commands put the weather on hold (`SetWeatherOverride`); the weather system's requests are remembered and come back with `off`.

