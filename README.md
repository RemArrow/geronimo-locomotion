# Locomotion for Geronimo

A [GML](https://github.com/RemArrow/geronimo-mod-loader) plugin that gives Geronimo three movement speeds instead of
"walk, then flat-out tac-sprint":

- **Walk**: the stick alone, at the game's own walk speed (1.75 m/s). Unchanged.
- **Jog**: click the stick. 3.0 m/s by default.
- **Sprint**: keep the stick clicked **and swing your arms** like you're running. 4.5 m/s by default. Stop
  swinging and you drop back to a jog; let go of the click and you walk.

Requested by playtester King: walking was fine, but the stick click went from 0 to 100.

## Install

Needs [GML 2.4.2 or newer](https://github.com/RemArrow/geronimo-mod-loader/releases). Install it from GML Manager, or
close the game and extract `Locomotion-*.zip` from
[Releases](https://github.com/RemArrow/geronimo-locomotion/releases) into `...\GERONIMO\Geronimo\Binaries\Win64`.
That gives you `GML\plugins\Locomotion\Locomotion.dll`. Settings appear in `GML\config\com.remarrow.locomotion.cfg` after the
first launch.

## Why the stick click felt like 0 to 100

The game's movement is a small component on the player (`BP_MovementComponent`, decompiled from the shipped build):

- At spawn it takes walk = the character's `MaxWalkSpeed` (175 cm/s), jog = 2 × walk (350) and sprint = 1.5 × jog
  (525).
- Each frame, on your own machine: no click → walk; click → jog; click **and** your two controllers' speeds added
  up past 1.5 m/s → sprint.
- But those are the controllers' speeds **in the world**, and that includes your own movement. As soon as you jog,
  each hand is moving at 3.5 m/s with you, so the game decides you're swinging your arms and you're sprinting at
  5.25 m/s almost straight away.

So the game already meant to have arm-swing sprinting. It just measured the swing wrong.

## What the plugin does

- It takes over that per-frame decision for **your own** player (the game's version is skipped) and measures the
  arm swing properly: each hand's movement **relative to your headset**, both in the VR play space. Walking, turning
  and snap-turning don't count; only your hands moving relative to your head do. The speed is smoothed over about
  0.3 s. Sprint starts when it passes `Threshold` and ends once it has stayed below 60 % of that for
  `StopAfterSeconds`, so the turn-around at the end of each swing doesn't drop you to a jog.
- **Multiplayer:** the game's character movement predicts on your machine and the server corrects it, so both have
  to use the same top speed. The game sends a speed change to the server with its own reliable RPC
  (`SetMaxSpeed`), and the plugin uses that same RPC. Only your own machine decides your speed, and the server just
  applies what it receives. That means it works whether or not the host has the plugin, and players without it keep
  the game's normal movement.

## Settings (`GML\config\com.remarrow.locomotion.cfg`)

| Key | Default | |
|---|---|---|
| `[General] Enabled` | true | false = the game's own movement |
| `[General] DebugLog` | false | logs your arm-swing speed every second while the stick is clicked, and every walk/jog/sprint change, to `GML\LogOutput.log`. Use it to tune `Threshold` |
| `[Speeds] JogSpeed` | 3.0 | m/s (the game's walk is 1.75; its jog was 3.5) |
| `[Speeds] SprintSpeed` | 4.5 | m/s (the game's sprint was 5.25) |
| `[ArmSwing] RequireArmSwing` | true | false: swinging still sprints, and so does jogging for `SprintAfterSeconds` while moving |
| `[ArmSwing] Threshold` | 0.6 | m/s of hand movement relative to the headset (smoothed). Lower = easier to sprint |
| `[ArmSwing] BothHands` | true | true: the average of both hands counts. false: the faster hand counts, so you can swing one arm while holding a gun in the other |
| `[ArmSwing] StopAfterSeconds` | 0.5 | how long the swing may slow down before you drop back to a jog |
| `[ArmSwing] SprintAfterSeconds` | 2.5 | only with `RequireArmSwing = false` |

Speeds below the game's walk are raised to it, and sprint is never slower than jog.

## Tested

In game, flat (`-nohmd`) in TrainingGrounds, using the test harness in `tests\LocomotionDev` (`tests\run_test.ps1`
snapshots and restores your saves, configs and plugins). The harness walks the player forward, calls the game's own
stick-click handler and moves the two motion controllers in opposite 25 cm swings at 1.5 Hz. Ground speeds measured:

| Stage | Top speed | Ground speed |
|---|---|---|
| walking | 175 | 175 cm/s |
| stick clicked | 300 | 300 cm/s |
| clicked + arm swing (measured swing 1.6 m/s) | 450 | 450 cm/s |
| swing stopped, still clicked | 300 | 300 cm/s |
| released | 175 | 175 cm/s |

## Not tested yet

- **In VR with real arm swings.** The default `Threshold` (0.6 m/s) is an estimate: a running arm swing is roughly
  1 to 1.5 m/s, while aiming and looking around should stay well under it. If sprint is hard to trigger or comes on
  when you don't want it, turn on `DebugLog` and look at the numbers.
- **A two-player session.** The plugin uses the game's own speed RPC, so the host should agree with the client's
  speed, but this hasn't been run with two copies of the game yet.

## Build

`build.bat` (Visual Studio 2022, GML SDK from `..\ModLoader\include` or `external\gml`). `build.bat install`
copies the plugin into the game.

On Linux, `build.sh` (zig) does the same and `tests/run.sh` runs the harness under Proton.
