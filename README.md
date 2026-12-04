# Poly Police

A first-person police simulator for the **PlayStation 3** (homebrew, PSL1GHT), set in
Hudson City, a fictional New York. You patrol Midtown in your cruiser: run radar, pull
cars over, question drivers, run IDs and plates through dispatch, write tickets, make arrests,
chase suspects (in the car and on foot), and book them at the 27th Precinct.

Everything you see and hear is generated in code: cars, people, buildings, the city,
the siren and engine sounds. There are no model or audio files.

> **Status:** core gameplay and AI behaviors done. The open world comes next (see Roadmap).

## Install on your PS3

You need a PS3 running HEN or CFW.

1. Get `polypolice.pkg` from the **Releases** page (`latest`), or from the newest
   run under **Actions**, in the `polypolice-ps3` artifact.
2. Copy it to the root of a FAT32 USB stick.
3. On the PS3: **Package Manager → Install Package Files → Standard**, then pick it.
4. Launch **Poly Police** from the Game column.

If the world looks inside-out (you can see through walls, but not out of car windows),
press **Start** and turn on **Graphics fix: inside-out models**. The RSX triangle winding
couldn't be verified without real hardware; this setting covers both cases.

## Controls

| | In the car | On foot |
|---|---|---|
| Left stick | Steer | Move |
| Right stick | Look around the cabin | Look |
| R2 / L2 | Gas / brake (hold L2 when stopped = reverse) | R2 sprint |
| Square | Handbrake | Tackle a fleeing suspect · hold to handcuff |
| Circle | Emergency lights | Back (menus) |
| L3 | Siren: off → wail → yelp | |
| R3 | Horn | |
| L1 | Pull over the car ahead (lights must be on) | |
| R1 | Use the CAD laptop (D-pad ◄ ► switches tabs) | |
| Triangle | Get out | Get in · put cuffed suspect in back seat |
| Cross | | Talk / choose · stop and question a pedestrian in front of you |
| Select | Police radio (accept calls, backup, Code 4) | |
| Start | Pause | |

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

### PC tests and previews (no PS3 needed)

```sh
make -f tests/Makefile.pc test      # plays through stops, arrests, pursuits, callouts, CAD
make -f tests/Makefile.pc preview   # CPU-rendered screenshots into ./preview/
```

## Project layout

```
source/core/        math (vectors, matrices, random)
source/game/        the simulation: world, car physics, people, AI drivers,
                    police procedures, CAD, procedural audio (no PS3 code here)
source/render/      procedural meshes (Models.cpp: cars, people, street furniture;
                    Mesh.cpp: buildings, streets, cabin), scene/HUD building, font
source/platform/ps3 RSX renderer, controller, audio output, main loop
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
- [ ] Open world: more of Manhattan (avenues, bridges, Central Park, boroughs), streaming
- [ ] Night shifts, weather, more callout types, partner officer
