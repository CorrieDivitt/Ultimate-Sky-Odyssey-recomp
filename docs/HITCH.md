# HITCH (fault 20): a slow disk must not freeze the game (builder, 2026-12-16)

O = observed, I = inferred, G = guess. Build `skyo_next3` (skyo_next2 + this; exe `build\native-skyo_next3\ps2run.exe`), branch `nodiskwait`. Tests and logs: `build\hitch1\` (not in git).
skyo_vr, skyo_vf, skyo_hfr, skyo_next, skyo_next2 were not rebuilt: md5 before and after identical (`build\hitch1\md5_before.txt`).

## Known before this work (given by the coordinator)
- O: the owner's game freezes for 30-530 ms now and then, picture and sound together; `frames.txt` shows low cpu_ms and no window/sound wait. Drive F: (SATA SSD Lexar NS100) stalls on small writes: 28.6 s once, 32-63 ms nearly idle; C: showed no stall.
- O: run47 (old main build): frames 4445 (530 ms), 6361 (76), 6765 (75), 9211 (37), 9509 (31), 9816 (55), 10469 (45), 10477 (37); only 6361 and 6765 fit a 4 KB write of steer.log.

## What blocks the emulation thread (O, from the new timer in the replays; the owner's own stalls are not reproduced here)
- O: **disc reads**: `disc::read` runs on the emulation thread (`[block] field 1046 ... read 32.5 ms disc.iso bytes 6144 offset 1083420672`, cold file cache, `a_short`). Not a write: the game reads while it plays.
- O: **steer.log** (`vr_bridge.cpp`): the EE thread's "v" lines and the render thread's "c" lines share one mutex, and the fwrite ran inside it. With a slow write on any thread, the EE thread waits for the lock: `[block] field 109 ... lock 500.5 ms g_steer_log_m` (slow-disk test). So a stall of the render thread's write also froze the game.
- O: **frames.txt** (every frame, flush every 60) and the **pad recorder** (`rec_flush` every 60 frames): writes on the EE thread (`write 500.7 ms frames.txt`, test). The recorder was not exercised by a slow-disk run (only by `r_*` runs).
- O: **memory card save**: `[block] field 18284 ... write 130.6 ms memory card file (back-up, write, replace) bytes 8650752` (n3, a game save with a warm disk). The card write (copy of the old card, 8.6 MB write, fsync, replace) is on the EE thread; kept as it is (safe), only measured.
- I: the other frames over 28 ms in the 5 minute replay are the game's own computation (thread cpu about equal to the frame time, `unexplained` with cpu ~31 ms).
- G: run47's 530 ms freeze at frame 4445 and the stalls not fitting steer.log may be disc reads or the card; not provable from here (the replay disk is quiet).

## What was added (runtime: `tools\pnr_patches\skyo_hitch.patch`, 4 new files + 8 edited; each edited file has `.bak_20261216_hitch`)
- `SKYO_BLOCK_LOG` (1 emulation thread, 2 every thread, 0 off): every read / write / lock wait over 8 ms on the EE thread is one `[block] field N time hh:mm:ss.mmm read|write|lock <ms> <what> bytes B offset O` line; every game frame over 28 ms is `[block] frame field N ... took X ms: waits (read, write, lock) + window thread + frame limiter / sound clock + menu hold; unexplained U ms (thread cpu about C ms)`. Timed: disc reads, steer.log, frames.txt, recorder, new VU1 program files, card file, all mutexes in `vr_bridge.cpp` / `vr_render.cpp` (`ps2::blk::Lock`). Lines go through the writer thread.
- `SKYO_ASYNC_LOG` (0 off): one writer thread (`runtime\src\blocklog.cpp`, `ps2::alog`) with a queue for steer.log, frames.txt, the pad recording, new VU1 program files and the timer's lines; the game never waits. Over 32 MB queued: log writes are dropped and counted (`[alog] ... dropped`), the recording never. The writer flushes every 250 ms; normal exit (window, main, atexit) drains it; a crash handler calls a lock-free kick (waits up to 1.2 s). stderr already goes through the runtime's own pipe + copy thread (`LogTee`, 1 MiB pipe, about 4 KB/s measured), so it was left alone.
- `SKYO_DISC_RAM` (1 on, 0 off): `runtime\src\disc_ram.cpp` reads `disc.iso` into memory in 1 MiB blocks on a below-normal thread (the blocks after the game's last read first; waits while a game read runs and 25 ms after), only with 8 GB free (else `[disc-ram] off: ...`). A read whose blocks are all in memory is a memcpy, else the file as before; bytes and emulated timing unchanged.
- `SKYO_TEST_SLOW_DISK=<ms>[:<every Nth write>[:<every Nth read>]]` (test only, off): sleep before some writes (in the writer thread when async is on) and disc file reads.
- skyo_next3 defaults (`kHitchDefaults`, flag `SKYO_HITCH_BUILD`): all three on; line `(default next3)` in the first stderr line. The runtime reads the variables itself and does nothing when they are unset, so other builds are unchanged.

## Checks (hidden, muted; recording 2026-12-15_15-09-24, 18800 fields, 305 s each; `build\hitch1\out\`)
- O: n2 (skyo_next2), n2b (again), n3 (defaults), n3off (all three = 0). steer.log: 'o', 'u', 'c' lines identical in all four; all 18720 'v' lines have identical flight state (heading, pitch, position, alt, kmh). The camera columns a b W H of 'v' lines differ in fields 670-776 (n3 107 lines, n3off 108, n2b 125 against n2): start-up renderer timing, same size of noise between two skyo_next2 runs.
- O: panel and panelA pictures at fields 5000, 10500, 16800 byte-identical in n3, n3off, n2b. `eyes` differ in 40-24,206 of 15.1 M bytes, by at most 3/255 (n2b against n2 too: 2087 and 40 bytes, max 2): the known run-to-run noise.
- O: switches off: no `[block]`, `[disc-ram]`, `[alog]` line; first stderr line shows the three `=0(env)`.
- O: n3 5 minutes, frames over 28 ms: field 1066 (29.4 ms, cpu, nothing waited) and field 18285 (131.9 ms: card write 130.6 ms). `frames.txt` of the run lists the same two. Image load: 0.7 s (warm file cache, 3.0 GB/s), 5.7 s (cold, 386 MB/s, game running); `[disc] reads this run: 191, 65 MB, 3.3 ms in all`. Memory (private bytes / working set, 5000-field replay): skyo_next2 2.75 GB / 0.7 GB, skyo_next3 4.93 GB / 2.9 GB (+2.2 GB: the image); with `SKYO_DISC_RAM=0` 2.74 GB / 0.7 GB.
- O: slow disk `500:300:10`, 7000 fields: fixes off (`s_off`) 111 frames over 28 ms, 106 over 400 ms (83 write, 12 read, 11 lock); fixes on (`s_on`) 2 (field 41: a 500 ms read before the image was in memory; field 1068: cpu). After the image was loaded (1.5 s): none.
- O: recorder: with `--rtc` fixed, the recordings of async on and off are byte-identical except the path lines (`q_on`, `q_off`); killed with TerminateProcess at 30 s (`r_kill`): recording complete to frame 2340 (the kill came at about 2352), frames.txt to 2351, steer.log to 2352, last lines whole.

## Not checked
Headset; the owner's real drive stalls; a crash (only kill and normal exit); the new-VU1-program file path (no new program in these replays); a long run with a full queue (drop path); the flat runtime (patch not applied there); Linux (disc image in memory is Windows-only).
