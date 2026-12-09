# Poly Police

A first-person police simulator for the **PlayStation 3** (homebrew, PSL1GHT), set in
Hudson City, a fictional New York. You patrol Manhattan from 41st to 70th Street, Central Park
and, over two bridges, the boroughs of Brookfield and Northport. In your cruiser you run radar, pull
cars over, question drivers, run IDs and plates through dispatch, write tickets, make arrests,
chase suspects (in the car and on foot), and book them at the 27th Precinct.

Everything you see is generated in code: cars, people, buildings, rooms, the city (no model
files). The sound effects and the soundtrack were made with ElevenLabs (`assets/`).

> **Status:** core gameplay, AI, enterable buildings, 11 vehicle types, high-poly people,
> rumble, sound effects, a soundtrack, the open world, weather, day and night shifts, seven
> kinds of callouts plus three in Northport, a partner, EMS and fire, air support and a K-9 unit,
> the subway, career ranks, two boroughs and a PS Vita edition are done (see Roadmap).

## The city

- **Manhattan**: 11 avenues (12th Ave to 1st Ave) and 30 streets (41st to 70th). Midtown towers
  around 7th Ave, pre-war apartment houses facing the park, warehouses along the Hudson.
- **Central Park**: 8th Ave turns into Central Park W. Stone walls with gates, a loop drive,
  the lake, rock outcrops, the Great Lawn and about a thousand trees. 65th St cuts across it.
- **Kingsbridge** (at 53rd St): the deck climbs to 18 m between two stone towers with cables;
  cars slow down on the climb and roll faster coming down.
- **Northport Bridge** (at 65th St): a rust-red steel truss with red warning lights, further uptown.
- **Brookfield**: across the river. Front St, Kent Ave and Bedford Ave, low brick walk-ups and
  rowhouses, a waterfront promenade.
- **Northport**: across the Northport Bridge. Vernon Blvd, Crescent Ave and Steinway Ave,
  30th Rd to 37th Rd: old warehouses and factories, new glass towers along the water.
- **Green guide signs** over both ends of both bridges, and name plates on the Northport truss.
- **The subway**: four stations you can walk down into: 49 St - 7 Av, 45 St - 10 Av (by the
  precinct), Lexington Av - 59 St and Kent Av - N 4 St. Green globe lamps mark the stairs; down
  below there are white tile walls with the station name, benches, and the silver H train
  pulling in, opening its doors and heading off into the tunnel. Commuters wait, board and get
  off. Your partner (and your prisoner) follow you down the stairs.

Only the blocks around you are built in full detail. A second PPU thread builds them as you
drive and the far blocks are freed; everything further out is drawn as a light version.

## Install on your PS3

You need a PS3 running HEN or CFW.

1. Get `polypolice.pkg` from the **Releases** page (`latest`), or from the newest
   run under **Actions**, in the `polypolice-ps3` artifact.
2. Copy it to the root of a FAT32 USB stick.
3. On the PS3: **Package Manager → Install Package Files → Standard**, then pick it.
4. Launch **Poly Police** from the Game column.

**One-click install / update (from a PC):** needs webMAN MOD on the PS3 (it comes with most
HEN/CFW setups). Put `install_ps3.py`, `install_vita.py` and `INSTALL_PS3.bat` (Windows) or
`install_ps3.sh` (Mac/Linux) in one folder and double-click `INSTALL_PS3.bat`. The first time it
asks for the PS3's IP (Settings → Network Settings → Settings and Connection Status List). It
downloads the newest `polypolice.pkg`, sends it to `/dev_hdd0/packages` over FTP and asks webMAN
to install it. If webMAN's web page can't be reached, install it from **Package Manager →
Install Package Files → Standard** (it's already on the hard drive). It also copies the game's
`boot_log.txt` (written next to EBOOT.BIN at every start) into `ps3_logs/` and says how the last
start went, and lists what changed since the build on your PS3.

If the world looks inside-out (you can see through walls, but not out of car windows),
press **Start** and turn on **Graphics fix: inside-out models**. The RSX triangle winding
couldn't be verified without real hardware; this setting covers both cases.

## PS Vita edition

The same game on the Vita, built as `polypolice.vpk` (also on the release page).

- **People are PS1-style** low-poly figures (about 700 triangles each, flat-shaded), with the
  same animations. Cars keep their full models.
- **Front touchscreen:** the in-car screens are real controls.
  - Tap the lower half of the view and your officer glances down at the controls for a few seconds.
  - Light controller: LIGHTS, WAIL, YELP, hold HORN, STOP (pull over the car ahead), RADIO.
  - Laptop: tap it to open the CAD, tap the tabs, tap the page to accept a call or run a check.
    Tap the road to put it away.
  - GPS: tap the map to set a route there.
  - Menus (traffic stops, radio, pause): tap a line to choose it.
  - Drag on the view to look around. On foot, tap to do what the prompt says.
  - Drag the laptop page up or down to scroll the CASES tab.
- **Buttons:** R = gas / sprint, L = brake / reverse, Circle = lights, Select = radio,
  Start = pause. Sticks, D-pad and the face buttons work as on the PS3. On a PS TV with a
  DualShock the PS3 layout and rumble are used.
- A lighter world shader (half the instructions): plain building facades without window frames,
  bricks, street wear or puddles; the same lighting otherwise.
- Shorter draw distance and closer haze. The CPU and GPU are clocked up while the game runs.

**One-click install / update (from a PC):** download `install_vita.py` plus `INSTALL_VITA.bat`
(Windows) or `install_vita.sh` (Mac/Linux) from this repo, start VitaShell's FTP (press SELECT),
then double-click `INSTALL_VITA.bat`. The first time it asks for the Vita's IP. It downloads the
newest `polypolice.vpk` from the release page and sends it over Wi-Fi:

- first time: the VPK goes to `ux0:data`; press Cross on it in VitaShell once to install.
- after that: only the changed files are copied straight into `ux0:app/PPOL00027`, so updating
  is just double-clicking again (close the game on the Vita first).
- it shows which build is on the Vita and which is newest, and lists what changed since your
  build (it leaves a note in
  `ux0:data/PolyPolice/installed_build.txt` each time it installs).
- every run also copies the game's logs (`boot_log.txt`, `shader_log.txt`, `error.txt`) and the
  newest crash dump off the Vita into `vita_logs/`, says how the last start went, and writes a
  crash report next to a new dump. `INSTALL_VITA.bat --logs` only copies the logs.

It only needs Python 3 (from python.org, with "Add Python to PATH" ticked). Keep
`INSTALL_VITA.bat` and `install_vita.py` in the same folder. The window stays open at the end
so you can read what happened. Before copying it checks the memory card has room, if VitaShell
can tell it. Options: `--full` sends every file, `--vpk file.vpk` uses a VPK you
already have, `--ip 192.168.1.23` skips the saved IP.

**First start:** the shaders are compiled on the Vita the first time (the loading screen says
so); after that they come from `ux0:data/shader_cache`, so later starts are quick.

**If it won't start:** the game needs `ur0:data/libshacccg.suprx` (the installer warns if it's
missing). If the shaders can't be compiled, the game goes back to the LiveArea and leaves
`ux0:data/PolyPolice/error.txt` and `shader_log.txt` explaining why. While it loads, the game
shows each step on screen and writes it to `ux0:data/PolyPolice/boot_log.txt` (with free
memory), so if it ever stops loading, that file says where. Each installer run is
logged in `install_vita_log.txt` next to the installer.

**Crash dumps:** if the Vita shows an error code, copy the newest
`ux0:data/psp2core-*.psp2dmp` to the PC and run
`python3 tools/read_vita_crash.py psp2core-....psp2dmp polypolice.vpk` (the .vpk of the same
build). It shows why the game stopped, the call chain, and the system function it died in
(`pip install capstone` for the instructions; `--db path/to/vita-headers/db/360` for every name).

**Updates by itself:** when the Vita is on Wi-Fi, the game asks GitHub which build is newest a
few seconds after it starts. If it's newer, it downloads it in the background while you play
(`ux0:data/PolyPolice/update/polypolice.vpk`; Pause > Updates shows the progress). The new build
installs the next time you start the game, or right away with Pause > Updates > **Install now**
(it saves first, then restarts into the new build). Needs unsafe homebrew enabled in HENkaku
settings, like VitaShell. A build that fails to install is kept as `.failed` and explained in
`ux0:data/PolyPolice/error.txt`.

**Update from an iPhone (iOS Shortcut + VitaDrop):** still works, for when the Vita has no Internet. with VitaDrop open on the Vita, one tap on
the iPhone sends the newest build; the game installs it by itself the next time you start it (it
unpacks the newest `ux0:data/VitaDrop/polypolice*.vpk` over itself and restarts; needs unsafe
homebrew enabled in HENkaku settings, like VitaShell). Make the Shortcut once in the Shortcuts app:

1. **Text**: your Vita's IP as VitaDrop shows it (just the numbers, like `192.168.1.23`).
2. **Get Contents of URL**: `https://github.com/erinthegato/Poly-police/releases/download/latest/polypolice.vpk`
3. **Get Contents of URL**: `http://`*Text*`:8080/upload?name=polypolice.vpk` — tap *Show More*:
   Method **POST**, Request Body **File**, File = *Contents of URL* (from step 2).
4. **Show Notification**: "Sent. Start Poly Police on the Vita to install it."

The first install still goes through VitaShell once (or `INSTALL_VITA.bat`).

**Install by hand:** install `polypolice.vpk` with VitaShell. The shaders are compiled on the Vita
when the game starts, which needs `ur0:data/libshacccg.suprx`. Most vitaGL games need it too;
if you don't have it, extract it once with ShaRKF00D.

**Build:** `docker run --rm -v "$PWD":/src -w /src vitasdk/vitasdk:latest sh tools/build_vita.sh`
(or `make -f Makefile.vita` with vitasdk and vitaGL installed). After editing a shader in
`shaders/`, run `python3 tools/make_vita_shaders.py` to update the Vita copies.

## Controls

| | In the car | On foot |
|---|---|---|
| Left stick | Steer | Move |
| Right stick | Look around the cabin | Look |
| R2 / L2 | Gas / brake (hold L2 when stopped = reverse) | R2 sprint (taser: fire), L2 draw and aim; D-pad ► pistol / taser |
| Square | Handbrake | Tackle a fleeing suspect · hold to handcuff |
| Circle | Emergency lights | Back (menus) |
| L3 | Siren: off → wail → yelp | |
| R3 | Horn | |
| L1 | Pull over the car ahead (lights must be on) | |
| R1 | Use the CAD laptop (D-pad ◄ ► switches tabs) | |
| Triangle | Get out | Get in · put cuffed suspect in back seat |
| Cross | | Talk / choose · stop and question a pedestrian · talk to people in shops |
| Select | Police radio (accept calls, backup, Code 4) | |
| Start | Pause | |

Walk up to a shop door and it swings open: delis, diners, office lobbies and the
27th Precinct have real rooms inside. The pause menu (Start) has **Vibration** and **Music** switches.

**The 27th Precinct** has a lobby with the raised sergeant's desk, a locker room, a back
corridor with a booking station, and two holding cells. To book on foot, walk your handcuffed
suspect up to the **sergeant's desk**; then walk them through the back to the cell the sergeant
names (they follow your footsteps) and the door slams shut behind them (+10). Leave the building
first and the desk puts them away for you. The **rank board** in the lobby (Cross) shows your
rank with a gold star and what the next one takes.

More of the station house:
- **Interview room** (back corridor): sit at the table with Cross to bring a prisoner from the
  cells. Ask about the arrest, offer a good word, or lean on them. Prisoners caught with guns,
  drugs or stolen goods often know something. A lead (+25) opens a **case** with a **search
  warrant** for one of the city's rooms: knock and announce at the door (Cross), backup breaches,
  then clear the left, right and back of the room (walk to each) and search it (Cross). Whoever
  was inside puts their hands up (or runs). The evidence points to the second suspect: either on
  a corner (the GPS shows the area; an amber arrow appears over them up close) or a **stakeout**:
  park where you can see their door, not too close, and wait until they come out and drive off,
  then pull them over. Book them to close the case (+150). Hard cases ask for a lawyer.
- **Court day**: every arrest you book waits for testimony at **Hudson City Criminal Court**, a
  columned courthouse a few blocks from the precinct (your locker report can put it on the GPS).
  Walk in, step up to the witness stand and press Cross. The defense asks whether you ran the ID
  and what your probable cause was. Answer what you actually did for a conviction (+40, or +50
  with the evidence logged); get it wrong and the case is dismissed (-20). The laptop's **CASES**
  tab lists each arrest's facts so you can check them before you testify.
- **Evidence**: anything you seize in a search (guns, drugs, stolen goods) has to be vouchered at
  the **Property & Evidence** window in the precinct's back corridor (Cross, +15 per item).
  Unvouchered evidence gets the case thrown out.
- **Raids**: people found inside put their hands up; pat them down (Cross) before you cuff them.
- **Stakeouts** have a suspicion meter: park too close, step out near the door, or show your
  lights and they make you and run. Halfway through, someone checks the street from the doorway.
- **Roll call**: once per shift, walk up to the lieutenant's podium in the back room. You get
  your sector and a **BOLO** (car, colour, plate, why). The car shows up in traffic a while later;
  the radar flags its plate, and stopping it pays +50. The BOLO also sits on the CAD's Call tab,
  and the CAD's **Shift** tab keeps the running numbers for the tour.
- **Your locker** also has the **first aid kit and fresh vests**: walk up hurt or with a used
  vest and Cross patches you up to full. Otherwise it gives the **end-of-tour report**: arrests, citations, warnings, court results,
  BOLO stops, leads, cases, points and the lieutenant's verdict. File it (save) or sign off and
  start the next tour.
- **The station is busy**: officers walk out to the lot and drive cruisers out through the gate
  (waiting for a gap in traffic), others pull back in, park and head inside, and the desk phone rings.
- **The lot** (fenced, left of the station house): a cruiser and a police utility wait in their
  bays (the gate has a proper curb cut). Get in one to sign it out as your patrol car (the utility needs Senior Officer). Park in
  the **paint bay** and press Cross on foot to cycle through the paint schemes you've unlocked.
- Prisoners and your partner follow your footsteps around desks, counters and walls.
- **At night** the station's overheads go down, the desk lamp glows, and now and then a drunk
  sleeps it off in cell B (talk to him through the bars). Walk out with evidence you haven't
  vouchered and dispatch reminds you over the radio. Criminal Court has its own grey **C** on the GPS.

## Damage and health

- **Cars dent where they're hit**: a nose-first crash caves in the front, a side hit pushes in the
  doors. Hard hits break headlights and taillights, crack the windshield (you see the spider web
  from the driver's seat) and blow tires on corner hits. A crumpled front loses power, a flat
  pulls the car to one side and slows it, and a wreck hit again can catch fire (get out). The
  gauge cluster shows TIRE, LAMP, ENG and FIRE warnings.
- **Repairs**: park in the lot's paint bay and press Cross on foot (dents, tires, glass, lights).
  Out on the street with a wrecked car, pick **Request a spare car** on the radio: an officer
  drives a fresh cruiser to you, parks it and walks off. Get in and it's your car.
- **Crash scenes** come in three kinds: a T-bone (a caved-in nose into a crushed door side), a
  rear-end (nose into the trunk, tail lights smashed) or a rollover (the roof pushed down, glass
  cracked, scraped all round).
- **Tow trucks**: a yellow Hudson Towing flatbed comes for your old wreck after a spare, or for
  any car that can't drive when you pick **Request a tow truck** on the radio. It pulls up, winches
  the wreck onto its bed (the flatbed tips into a ramp) and drives off with it. Towed cars end up
  at the **Hudson Towing impound yard** in Northport (yellow **T** on the GPS): a fenced lot full of
  impounded cars, with your wrecks in the first row; the clerk at the trailer reads you the log.
  Owners come in now and then to collect their cars: check their release papers at the window
  (Cross). Most check out and they drive off through the gate; now and then the papers are forged.
  At night the yard's alarm goes off now and then: get there and someone rams an impounded car out
  through the gate.
- **Your sidearm**: on foot, hold **L2** to draw and aim (you walk slowly, no sprinting). Put
  the sights on an armed suspect and press **Cross** to order "Police! Drop the weapon!", or on a
  runner "Show me your hands!". They may comply (hands up, the gun on the ground counts as
  evidence), keep running, or fire and bolt; it works better from behind cover. Pointing it at a
  bystander just gets you a "holster it". Release L2 to holster.
- **Taser**: **D-pad right** on foot switches between the pistol and the taser. Aim with L2 and
  fire with **R2**: it reaches 7.5 m and drops a runner, a gunman or someone who squares up long
  enough to cuff them. Two cartridges; fresh ones are in your locker. Tasing someone who wasn't a
  threat is an unjustified use of force (-30). Every time you point a weapon at someone and every
  taser hit goes into the **use-of-force** log: the CAD's Shift tab and your end-of-tour report.
- **Bodycam**: your camera keeps the last few seconds; drawing on someone or firing the taser saves
  a clip. The CAD's **CAM** tab replays it as an overhead view (you, the subject, other officers and
  bystanders, the taser wires) with a timeline; D-pad up/down picks older clips.
- **Dashcam**: the cruiser's camera saves a clip when a vehicle pursuit starts or you crash hard.
  The CAD's *CAM* tab plays it back from above, starting a second before the event: cars as boxes
  with a nose, the suspect's car in red.
- **Hospital escapes**: leave a prisoner at the ER and drive far off, and he may slip out the door
  (rolled once per stay). That's a felony warrant and a foot pursuit.
- **Internal Affairs**: after an unjustified use of force, IA waits for you in the precinct's
  interview room with your bodycam footage. Tell it straight (a reprimand, -50), defend it (the
  footage says otherwise: suspended for the rest of the tour, -200), or ask for your union rep
  first: the PBA delegate walks in the front door about 45 seconds later and goes back to the
  interview room (he walks out again afterwards). Sit down again and let
  him do the talking: with a clean file it ends in counseling (-20, nothing written down), with a
  reprimand already on file it's another reprimand (-50), but never a suspension. Reprimands
  stay in your file between tours.
- **Appeals**: a dismissed case can come back. If it was thrown out because the evidence was
  never vouchered, voucher it at the property window and the ADA appeals. If your testimony
  didn't match, a witness may come forward a few minutes later (or the dismissal stands). Ready
  appeals are heard at the witness stand after your cases: say what's new (+30 if right, -10 if
  not).
- **Hurt prisoners** (tased, or hit by a car) can't be booked until Hudson General clears them:
  the GPS sends you to the ER bay; stop there and hand them over (Cross). A hospital cop watches
  them on a bed; when the doctor clears them, collect them inside and take them to the 27th.
- **Officer health**: on foot you have two bars at the lower right, **HP** (green) and the
  **VEST** (blue); they fade away when you're unhurt with a full vest. Armed suspects shoot back while they run (and a cornered gunman may fire and
  bolt); the vest stops most chest hits until it's spent. Cornered hostile suspects may throw
  punches (tackle them, Square), cars knock you down, and hard crashes hurt from the driver's
  seat. A car between you and the shooter is cover. HP creeps back to half on its own; the rest
  needs the first aid kit in your locker.
- **Officer down**: at zero HP dispatch calls a 10-13, you lose 50 points and wake up in
  **Hudson General Hospital**'s ER (the red **H** on the GPS) with your cruiser at the curb, sore and
  without a vest.
- **Hudson General's ER** is a real room: waiting chairs, the triage nurse at her station, the ER
  doctor, and three curtained bays. A hurt person sits on one of the beds (a shooting, a mugging, a
  crash): take their statement (Cross, +10). Some of them know who did it, which opens a case.
  Ambulances bring patients in (the one from your crash call drives to the ER), more often at
  night; after 22:00 the ER is dimmer, a security guard stands by the door and the waiting room fills up.
- Officers on duty (your partner, the precinct staff, patrol units) wear outer vest carriers with
  a POLICE placard.

## How a traffic stop works

1. Get behind a car. The **radar** on your dash shows its speed and plate (red = speeding).
2. Lights on (**Circle**), then **L1**. The driver pulls over… or runs.
3. Get out, walk to the driver's window, press **Cross**.
4. Ask for ID → run it through dispatch → breathalyzer, order out, search…
5. Decide: **ticket**, **warning**, or **arrest**. You need *probable cause*. Arresting
   someone with nothing on them is a wrongful arrest (big penalty). Releasing someone you
   know has a warrant also costs points.
6. Arrested? Walk them to your rear door (**Triangle**), then drive to the precinct
   (blue **P** on the GPS) and stop in front of it.

## Weather and shifts

The sky changes every few minutes (clear, overcast, rain, fog) and dispatch warns you. Rain
soaks the streets: they get darker and glossy with puddles that mirror the street lights at
night, cars lose grip and take longer to stop, and fewer people are out. The roads dry slowly
afterwards. In the pause menu you can hold one kind of weather, or start a day shift (08:00)
or a night shift (22:00). Late at night there are more drunk drivers, more red-light runners
and burglaries.

## Callouts

Dispatch offers calls (accept with Select / the CAD):
- **Drunk driver, stolen car, wanted felon** as before.
- **Shots fired:** an armed man on a corner; people run as you arrive. He may run.
- **Burglary in progress:** a shop is closed for the night and someone is inside. They run, or
  hide and you go in after them.
- **Crash with injuries:** request EMS on the radio, take the hurt driver's statement, deal
  with the other driver (they may be drunk). Forgetting EMS costs points.
- **Domestic disturbance:** take the caller's statement first. It only gives you cause to
  arrest if there really was an assault; otherwise a warning is the right call.

Northport calls (offered when you're in or near Northport):
- **Warehouse break-in:** a burglar loading a van, the driver waiting. They drive off, run,
  or give up; the man in the passenger seat is your partner's.
- **Street racing:** a coupe and a sedan flat out down Vernon Blvd. Hit your lights: the coupe
  runs, the sedan gives up (racing is arrestable).
- **Suspicious unloading at the docks** (mostly at night): crates going into a box truck on
  the waterfront road. Search the truck; your partner takes the second man.

## Your partner, EMS and fire

- **Partner officer:** rides in the passenger seat. On a stop they get out with you and cover
  the passenger side, run plates for you ("Partner: run that plate" on the radio), chase runners
  on foot and call things out. Facing an armed suspect they get behind the cruiser. When you
  arrest a driver, they pull the passenger out and run them (a warrant or drugs: cuffed; clean:
  free to go), and they walk prisoners to the back seat (it holds two). Turn them off in the
  pause menu if you like to work alone.
- **Air support (Air 3):** request it on the radio in a pursuit. The helicopter is overhead in
  about 15 seconds and the suspect can't lose you while it's watching; at night its searchlight
  follows them.
- **K-9 unit:** request it in a foot chase (Rex runs the suspect down) or on a traffic stop
  (Rex sniffs around the car and sits if there are drugs: that's your probable cause).
- **Ambulances and fire engines** drive to scenes with lights and sirens; traffic pulls over
  for them. Request EMS on a crash call, or see them on their own calls around the city.
- **Wipers:** D-pad up in the car (or tap WIPER on the Vita touchscreen). Rain beads up on the
  windshield and the blades clear it.
- **Saving:** your score, shifts worked, time on duty and options save on their own
  (PS3: in the game's folder, Vita: `ux0:data/PolyPolice/save.dat`).

## Career

Points and arrests carry over between shifts. Make rank: **Police Officer**, **Senior Officer**
(1,500 pts, 5 arrests), **Sergeant** (4,000, 15), **Lieutenant** (8,000, 30) and **Captain**
(15,000, 60). Every rank unlocks something for your patrol car in the pause menu: the police
utility and Highway navy paint, then Ghost grey, Midnight black and Heritage cream. The CAD shows
your rank and what the next one takes.

**Lieutenant's desk**: from Lieutenant up, the podium in the squad room is your desk after roll
call. Hand your open case to the detectives (they close it in about 90 s, usually +100), review
the shift's camera footage (+10 for each justified clip; an unjustified one goes to IA) or put
another unit on the street (up to two).

**Citizens at the front desk**: people you dealt with come back. A warning sometimes earns a
thank-you visit (+20), a citation or a mistake can bring a complaint (-15). They wait at the
front desk; press Cross to hear them out.

**Sergeant mode**: from Sergeant up, an extra unit patrols your district and the radio has orders
for them: **back me up** (the nearest free unit drives to you and stays a while), **take this
call** (hand an offered call to a unit, +5) and, in a pursuit, **set a perimeter** (units park on
the corners ahead of the suspect; a runner near a perimeter car can't slip away).

## The in-car screens

The UI lives inside the car:

- **Laptop (CAD):** *Call* (active incident, location, next step), *Person* and *Vehicle*
  query results with color-coded flags, and the incident *Log*.
- **Gauge cluster:** speed, revs, gear, engine warning.
- **Radar:** target speed (red), patrol speed (green), target plate.
- **GPS:** north-up map with your waypoint and the precinct.
- **Light controller:** shows lights / wail / yelp / horn.

## Build it yourself

GitHub Actions builds everything on every push (see `.github/workflows/build.yml`):

1. compiles the Cg shaders with PSL1GHT's `cgcomp` (needs NVIDIA's Cg toolkit),
2. builds `polypolice.pkg` in the `hldtux/ps3dev` toolchain container,
3. runs the PC tests and saves preview screenshots.

Locally, with the PS3 toolchain installed (`PS3DEV` and `PSL1GHT` set): `make pkg`.

### Sound and music

```sh
python3 tools/make_sounds.py   # assets/sfx/*.mp3   -> data/sounds.bin (built into the game)
python3 tools/make_music.py    # assets/music/*.mp3 -> pkgfiles/USRDIR/music/*.adp (4:1 ADPCM)
```

**XMB theme (manual step):** the PS3 plays `SND0.AT3` (ATRAC3plus) when the game's icon is
highlighted. Convert `assets/music/xmb_theme.mp3` with Sony's `at3tool` or the open-source
`atracdenc` (`atracdenc -e atrac3plus --container riff -i theme.wav -o SND0.AT3`, from a
44.1 kHz 16-bit WAV) and put the file in `pkgfiles/`; the next build includes it.

### Voiced radio (optional)

Dispatch, Air 3, K-9, your partners, suspects, the desk sergeant, Lt. Moran and the judge
speak their lines. All 74 lines are recorded and ship in `pkgfiles/USRDIR/voices.bin`. `make_voices.py` evens out the loudness of every line so shouts don't drown the radio. The game looks for
`voices.bin` (16 kHz IMA ADPCM, about 1 MB); without it every line still shows as a subtitle.

1. Record each voice as one take with the lines from `source/game/Voices.h` in order and a
   clear pause between them (we use ElevenLabs): `assets/voices/dispatch.mp3`, `air.mp3`,
   `k9.mp3`, `kowalski.mp3`, `reyes.mp3`, `suspect.mp3`.
   Or record single lines: put them in `assets/voices/lines/` named after the line
   (`DSP_PURSUIT.mp3` and so on); a single-line file wins over the take.
2. `python3 tools/make_voices.py` splits the takes at the pauses and writes
   `pkgfiles/USRDIR/voices.bin` (`--check` lists which lines it found).
3. Push: the PS3 .pkg and the Vita .vpk pick it up. Radio lines get a filtered
   walkie-talkie sound after the chirp; partner and suspect lines come from where they stand.

### PC tests and previews (no PS3 needed)

```sh
make -f tests/Makefile.pc test      # plays through stops, arrests, pursuits, callouts, CAD
make -f tests/Makefile.pc preview   # CPU-rendered screenshots into ./preview/
python3 tests/test_install_vita.py  # the Vita installer against a fake VitaShell FTP (needs pyftpdlib)
python3 tests/test_install_ps3.py   # the PS3 installer against a pretend webMAN (FTP + web page)
python3 tools/check_vita_shaders.py # Vita shaders: up to date, created as Cg, varyings line up, Cg syntax (with cgc)
```

## Project layout

```
source/core/        math (vectors, matrices, random)
source/game/        the simulation: world, car physics, people, AI drivers,
                    police procedures, CAD, rooms, rumble, audio mixer (no PS3 code here)
source/render/      procedural meshes (Models.cpp: cars, street furniture; People.cpp:
                    people; Rooms.cpp: interiors; Mesh.cpp: buildings, streets, cabin),
                    scene/HUD building, font
assets/             ElevenLabs sound effects and soundtrack (source MP3s)
data/sounds.bin     packed sound effects (made by tools/make_sounds.py)
source/platform/ps3 RSX renderer, controller, audio output, main loop
source/platform/vita vitaGL renderer, touchscreen, audio thread, main loop (Vita edition)
source/render/Touch.cpp  touchscreen controls (shared, tested on PC)
shaders/vita/       Vita copies of the shaders (tools/make_vita_shaders.py)
install_vita.py     one-click Vita install over FTP (INSTALL_VITA.bat / install_vita.sh)
vita/sce_sys/       Vita icon and LiveArea
shaders/            Cg shaders (world lighting, HUD/screens)
tests/              PC tests and the preview renderer
tools/make_font.py  regenerates the HUD font atlas
```

## Roadmap

- [x] Core gameplay: driving, traffic stops, CAD, arrests, pursuits, foot chases, callouts
- [x] First-person cabin with in-car screens, GTA IV-style handling and body roll
- [x] GTA IV-style models: smooth lofted cars with trim, lights and steel/alloy wheels; rounded people
      with faces, uniforms and hair; brick buildings with fire escapes, stoops, cornices and water towers;
      shop bays, traffic signals, steam stacks, street trees, subway entrances; brick, window, asphalt
      and sidewalk surface detail; lit windows and sodium street light at night
- [x] AI behaviors: working traffic signals and walk signs, drivers that obey lights (a few run reds),
      overtake, honk and pull over for sirens; pedestrians that walk the blocks, wait to cross, jaywalk,
      dodge cars, panic and stop to watch; other patrol units doing their own traffic stops and joining
      pursuits; line-of-sight pursuits with "last seen" updates; radio chatter; stop-and-question on foot
- [x] Enterable buildings: delis, diners, office lobbies and the precinct lobby (book suspects
      on foot), with staff you can talk to and doors that swing open
- [x] 11 vehicle types: sedan, taxi, SUV, van, hatchback, pickup, muscle coupe, box truck,
      city bus, police sedan and police utility
- [x] High-poly GTA IV-style people (~9,400 triangles up close, light version far away):
      sculpted faces, fingers, 9 outfits, 7 hair styles, 4 kinds of shoes, male and female
- [x] DualShock 3 rumble, recorded sound effects, a soundtrack that follows the action
- [x] Open world: 41st-70th St across 11 avenues, Central Park, two bridges over the East River,
      Brookfield and Northport; detailed blocks stream in on a worker thread, far blocks use a light version
- [x] Weather (clear, overcast, rain with wet streets and puddles, fog) and day / night shifts
- [x] Callouts: drunk driver, stolen car, wanted felon, shots fired, burglary in progress,
      crash with injuries (call EMS), domestic disturbance (take statements)
- [x] 48 rooms across the map incl. Brookfield pizzerias; joggers in Central Park, people on the bridge
- [x] PS Vita edition: PS1-style people, front touchscreen controls
- [x] Partner officer, ambulances and fire engines, wipers and rain on the glass, saving
- [x] Second borough (Northport) and a second bridge (steel truss)
- [x] Smarter partner (cover, passengers, back seat), Northport callouts, career ranks
- [x] Air support with a searchlight, K-9 unit, subway stations with trains
- [x] Voiced radio support (voice bank + walkie-talkie filter), bigger precinct with holding
      cells, locker room, rank board and the sergeant's desk
- [x] Interview room, roll call with a BOLO, the precinct lot with a paint bay, smarter prisoner
      and partner pathing
- [x] Detective cases from interview leads, end-of-tour report, a busy precinct (cruisers and
      officers coming and going, the desk phone)
- [x] Search-warrant raids, stakeouts, court day; fully voiced radio and partners
- [x] Criminal Court courtroom, evidence vouchering, female suspect voice, stakeout suspicion
- [x] Car damage (dents, tires, lights, glass, fire), officer health with a separate vest bar, spare cars
- [x] Sergeant orders (backup, hand off calls, perimeters), the precinct at night
- [x] Tow trucks, the sidearm (cover and order), Hudson General Hospital
- [x] Taser, the ER inside the hospital, the impound yard, vests on officers; desk sergeant, Lt. Moran,
      judge and second dispatcher voiced
- [x] Use-of-force log, impound releases, ambulance runs to the ER, the night ER
- [x] Bodycam replays, Internal Affairs, hurt prisoners checked at the ER, the yard alarm
