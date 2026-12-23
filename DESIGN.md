# Baby Maker Extreme, native: how it works

How the original game works, how this port is built and how it is checked. Claims are marked
[verified] (with how) or [guess]. Paths under work/ are local files made from the player's own copy
and are not in the repository.

## What the game is [verified 2026-11-18 unless marked]
- Xbox Live Indie Game "Baby Maker Extreme", released 8 Apr 2010 (GameInfo.xml). Package: Xbox 360
  STFS `LIVE` file, title ID 0x584E07D2 (shared by all indie games), content type 2, content folder
  `584E07D1`.
  Unpacked with tools/stfs.py (our own read-only STFS reader; follows the hash-table block
  chain, female/male packages) into the game folder.
- Program: four .NET (CIL) assemblies, all built for "Xbox 360.v3.1" (XNA Game Studio 3.1, .NET
  Compact Framework) [verified: RuntimeProfile strings]:
  | File | Size | Decompiled | What |
  |---|---|---|---|
  | BabyMaker.exe | 220,160 | 39 files, 16,555 lines (PropGenerator.cs alone 7,466) | the game |
  | RenderLibrary.dll | 80,384 | 48 files, 7,096 lines | the developer's engine: sprites, skeletons, cutscenes, input, avatars |
  | CharImportData.dll | 16,896 | 21 files, 1,162 lines | content data types (skeletons, costumes, anims, cutscenes) |
  | FarseerPhysics.dll | 170,496 | 88 files, 14,806 lines | Farseer Physics 2.1.2 (open source, Ms-PL) |
- XNA APIs (from metadata strings): SpriteBatch, BasicEffect + VertexPositionColor(Texture)
  primitives, SoundEffect, Song/MediaPlayer, GamePad + SetVibration, Storage, GamerServices
  (Guide, SignedInGamer, IsTrialMode, Avatar: AvatarDescription/AvatarRenderer/AvatarExpression/
  AvatarBodyType).
- Content: 159 `.xnb` (XNB version 4 = XNA 3.1, platform `x`, LZX-compressed, flag 0x80):
  textures and sprite sheets (images/, UI/, trophies/, upsells/), 6 SpriteFonts, skeleton/costume/
  anim data (outfits/others/stegersaurus, mouths, mouthanims), sound effects (sounds/exclaims 44,
  freesound/*), 2 Songs in sounds/incompetech (Kevin MacLeod; `.wma` + `.xnb` each).
- Two play modes on the start screen: Baby mode and Avatar mode (images/chooseOneScreen).

## How the game works [verified: decompile, work/decomp, unless marked]
The essentials:
- **Clock.** XNA's default fixed step (1/60 s), but every timer adds `ElapsedGameTime.Milliseconds`
  = 16, and physics steps by 0.016 s: the whole game runs at 96% of real time. Keep exactly: 16 ms
  per update, dt = 0.016f (float32). Phase ends depend on float32 sums of 0.016f.
- **Screens.** A stack: GameScreen, SplashScreen (5000 ms of game clock), LoadingScreen (builds a
  357-prop pool, one prop per update). Then PauseScreen / ScoreScreen / TrialPrompt / errors pushed on
  top. Each parent screen is flushed in its own sprite batch; depth only orders sprites within a screen.
- **GameScreen states:** LOGO_DRAW (title: A/Start on any pad claims it; after 2.5 s choose X = Baby
  mode, B = Avatar mode; restarts get a 2000 ms "get ready" instead) -> CHARGE_PHASE (contractions:
  LT/LB and RT/RB breathing in rhythm; then push: mash B) -> AIR_PHASE (the baby flies through
  randomly generated hospital rooms; X boost, A dive; hits on props score; stops when the baby has
  been still for 180 samples) -> ScoreScreen. Score = feet travelled + 30 per prop hit; 17 hit types
  feed 16 trophies plus a "no hits" trophy.
- **Physics thread.** Farseer steps on a second thread (Xbox hardware thread 3), only in AIR_PHASE,
  overlapping Draw and the next frame's input. Collision callbacks (scoring, particles, sounds,
  random draws, rumble) run on that thread with no locking. First run: no step on the first two AIR
  frames; restart: one extra step from Initialize. **Our choice** (reference and port): the step runs
  synchronously at the point the game signals the thread (end of GameScreen.Update), so a run is
  deterministic; step counts and the first-run/restart quirks are kept.
- **Randomness.** One `System.Random` (SceneRenderer.sm_rand), time-seeded, shared by both threads:
  the original is never reproducible run to run. Reference and port seed it (--seed) and the port
  implements .NET's subtractive generator. `GetRand(a,b) = (float)NextDouble()*(b-a)+a`.
- **Physics.** Farseer 2.1.2: gravity (0,170), 5 iterations, 4 contacts, distance-grid narrow phase,
  selective-sweep broad phase, revolute joints (softness 1) + angle joints (0.96-0.99). A C port needs
  34 of Farseer's 88 files (~2.5k lines). Quirks to keep: Mass doesn't change the moment of inertia;
  the wrapper's Enabled needs two calls to really add/remove; glow parts become pass-through after a hit.
  Broad-phase and draw lists use .NET's unstable List.Sort: the C port copies .NET's introsort.
- **Drawing.** Sprites only: one SpriteBatch, Deferred, straight alpha, layer depth 0.5, order from a
  depth sort; camera = zoom + offset; 1280x720 (1024x768 when the display isn't widescreen). The
  BasicEffect/primitive code is debug-only and unreachable. The engine's "additive" sprites were
  alpha-blended on the Xbox (3.1's SpriteBatch re-applies its own blend state at End()) [guess: from
  XNA 3.1 behaviour; to confirm against a video of the original]. Cutscene/TextBox/Backdrop/Spawner
  code is dead (no callers, no data).
- **Skeleton animation** (the splash dino only): linear keyframes on integer ms, a 1400-step rotation
  table, mouths in a 4x5 grid of 64x32 cells; advanced in Draw.
- **Audio.** SoundEffect cues (Play with volume, pitch), 2 WMA Songs ("Somewhere Sunny" title,
  "Big Rock" from launch) through MediaPlayer, checked every 60 updates and replayed when stopped.
- **Save.** XmlSerializer `optionSet` in container "BabyMakerStorage", file "SaveData.sav": version,
  music/SFX volume (x10), 20 high-score names + scores, message flags, ms played. Saved only on
  Restart. High-score name = the pad's gamertag.
- **Xbox-only.** Guide (visible/trial/marketplace/compose message), gamertags and gamer pictures,
  storage selector, avatars (Avatar mode: the player's avatar posed from the baby's limb angles;
  it also decides the baby's sex), SetProcessorAffinity. Trial mode changes gameplay (a wall after 15
  rooms): off in the port.

## Game logic (C, src/) [verified 2026-11-23 unless marked]
- Layout: engine.c (RenderLibrary: SceneRenderer, SpriteManager + the depth-sorted draw list,
  RenderSprite, CameraManager, ParticleManager/AnimateParticle, ControlManager, SoundManager, plus
  XNA's seeded System.Random, TimeTracker and a MediaPlayer that behaves like the reference's),
  props.c (PhysicsObjectManager, PhysicalRepresentation, PhysicsOutfit, Prop, PropPool, Room,
  RoomDrawer, RoomManager, PropSoundPlayer, GenericParticleImgs), player.c (Player, AwardPopup,
  HospitalScene, Contraction/PushManager, AnimatedRenderSprite), game.c (Game1, GameScreen,
  Splash/Loading screens, TransitionHelper, LogoScreenHelper), music.c (Mp3MusicPlayer),
  screens2.c (ScoreScreen, PauseScreen, CreditScreen, GenericErrScreen), character.c (the splash dino:
  CharacterManager, skeleton, keyframe animation, costume, VectorTools' rotation table), assets.c
  (textures, fonts' MeasureString, song durations from the package). harness.c runs routes and writes
  the reference's dump format, for testmain.c (build/babymaker-test, headless) and main.c's --test
  (build/babymaker; also --shot FRAME FILE). vk.c, input.c: the program and its renderer; sound.c, out.c: see Sound.
- Prop shapes come from the player's exe (src/proptables.c) and are built exactly as the
  CreateX methods would (sprites pass by pass, the bed depths drawn in order).
- The physics "thread" runs where the game signals it (end of GameScreen.Update in AIR_PHASE,
  end of Initialize on restart), as in the reference.
- Not yet ported or stubbed: costume mouths/eyes and child skeletons (the dino has none; character.c stops if it meets one),
  keyboard input (absent in test runs), trial mode (off: the
  pause menu's trial particles and Buy button are left out). Exit from the pause menu ends the
  test run after that update [guess: the reference's Game.Exit timing is not checked by a route].
- Routes (tests/routes/): smoke.route (make-smoke.py; title to score screen, 4200 frames),
  avatar.route (the same in Avatar mode),
  pause.route and err.route (make-menus.py; pause menu with every outfit piece, tips, volumes
  round the clock, credits, other games, pad unplug, restart level: 3410 frames; the score
  screen's B error box, A, then Y restart: 3500 frames). A "# visits:" line names the screens a route
  must reach and lockstep.sh fails without them: until 2026-12-22 pause.route pressed Start during "Get
  Ready", where the game ignores it, and so passed without ever opening the pause menu.
- The dump has `rand=N` after `music=` in both (NextDouble calls so far; the reference counts
  them with ref/shim/RefCore.cs CountingRandom), so a divergence shows at the first differing draw.
- tests/pixels.sh ROUTE "F1 F2.." [NAME]: shots from the reference and babymaker --test (lavapipe;
  PIX_GPU=hw for the machine's GPU), PSNR per frame (tools/imgdiff.py).
- Tests: tests/lockstep.sh ROUTE FRAMES [NAME] (REF_DIR=... to reuse a reference run's folder with
  dump.txt and draws.txt); tools/lockdiff.py prints the first differing frame, its fields and its
  first differing draw lines.
- Draw log (draws.txt; the dump's `dl=` is FNV-1a 64 of the frame's lines): "F <frame>", then
  D (sprite: texture asset name, x, y, src, packed RGBA, rotation, origin, scale, effects, depth),
  S (string: fontMap index, "text", same fields), B (Begin: the 16 matrix floats), E (End),
  C (Clear), P (DrawUserPrimitives type and count), A (avatar draw: its matrices and bones). Line forms as in
  our other XNA port's draw log, plus B/E/C/P/A.
- Facts the draw log settled [verified: draw lockstep]: the batch matrix is all zeros until the
  first SceneRenderer.MoveCamera (frame 0's first two batches, before the splash screen draws, use it); textures
  are named by the spelling first loaded, since ContentManager ignores case (GameScreen's
  "controllerButtons" is ScoreScreen's "controllerbuttons"); a Joint's state is its AnimBone's
  merged state object after the first update (aliasing kept in character.c).

## Asset layer (C, src/) [verified 2026-11-18 unless marked]
- src/pkg.c, lzx.c, xnb.c: shared with our other XNA port (package/folder reader, XNB
  LZX, textures/fonts/video), with this game's loaders appended to xnb.c: SoundEffect, Song, and
  the engine's Skeleton/Costume/Anim/Mouth/Outfit readers.
  Cutscene/Backdrop/Spawner readers are left out: no callers, no data files.
- tools/assetcheck.c: loads every .xnb by its reader name and prints a line with a checksum.
  tests/assets.sh: all 162 files load, identically from the folder and from the original package
  (~/.local/share/babymaker-native/package). tests/texcompare.sh: all 73
  uncompressed textures and font sheets are byte-identical to what FNA uploads in the reference;
  the 6 DXT textures match in size/format/levels (FNA3D can't read DXT back; frame hashes will
  check them).
- Fixed in lzx.c: R0-R2 start at 1 (the copy had 0; 6 textures lost bytes).
- Content facts: all 75 sound effects are XMA2 (tag 0x166), mono and stereo, rates 43,614-48,076 Hz
  [guess: odd rates are real; check against decoded sample counts and duration_ms]. FFmpeg's
  xma2 decodes them (see Sound). Songs: two WMA files (FFmpeg
  decodes WMA); a 3.1 Song .xnb stores its duration as an object (reader index + int), which FNA
  reads one byte early: the reference build corrects it (>> 8) [verified vs ffprobe: 114,729 and
  230,948 ms]. Music plays in real time (1/60 s per update), not the game's 16 ms clock.
- Custom data as decoded: the dino's skeleton has 15 joints, costume 8 parts on
  images/units/stegersaurus, idle 52 keys and walk 85 keys over 15 bones; mouthanims 22 animations,
  27 frames; outfit = fileSkeleton + fileCostume + [idle, walk]. All match the size
  arithmetic from the decompiled readers.

## Sound (src/sound.c, src/out.c) [verified 2026-12-21 unless marked]
- sound.c decodes and mixes, with no SDL: effects through FFmpeg's xma2 (the .xnb's own XMA2WAVEFORMATEX
  put back in front of the data as a RIFF file), each kept at its own rate; songs streamed through
  wmav2. All 75 effects decode in about 0.2 s, on the first SoundManager.GetSoundEffect. 58 are exactly the length their header states;
  17 are up to 64 samples (1.5 ms) short, a last partial block FFmpeg drops. Samples are clamped to
  full scale, as the Xbox's decoder writes 16-bit ones [guess: from what is known of the hardware].
- Volume is a plain factor, pitch a rate factor of 2^pitch, as FNA does. For MediaPlayer.Volume that is
  a [guess]: Microsoft's XNA page calls it a decibel scale with 0.0 = -96 dB, but then this game's
  default music volume, 0.4, would be -58 dB, too quiet to hear. A recording of the original would
  settle it.
- out.c queues an update's calls and applies them together with the volumes the update ended with: the
  game starts a song and then sets its fade-in's volume to 0. Music volume glides over each block.
- Checks: tests/lockstep.sh compares every play call with the original's (name, volume, pitch, music
  state per update). tests/sound.sh rebuilds the mix from that log in Python and compares it with what
  the program writes (--wav): the difference is about -148 dB on all three routes. A normal run through
  SDL's disk driver gives the title song at gain 0.400 with a -147 dB residual. The original can't be compared by
  ear or sample: FNA decodes neither XMA nor WMA here.

## Avatar (src/avatar.c, src/antavatar/) [verified 2026-12-21 unless marked]
- avatar.c is AvatarHandler: the bones it sets (71 local transforms, most left at identity), the
  world matrix and the camera (orthographic, one unit a pixel, looking along +Z, so world +X is
  screen left). The draw log's A lines hold every value it hands to AvatarRenderer.Draw, on both
  sides: identical on avatar.route (B at the choice; male and female), pause, smoke and err.
- src/antavatar/ turns those into lit triangles (AntBox 360's library, copied unchanged; fixes go
  there first). The figure is its stand-in, or the player's own 360sona .glb. vk.c draws it into the
  same 1280x720 image with a depth buffer cleared before each avatar.
- Layer [guess]: over every sprite queued before it, under those after it, which is what its depth
  asks for (1001: over the room and baby, under the HUD). The original draws it inside an open
  Deferred batch, so by XNA's documentation the earlier sprites would be flushed over it and hide
  it; players did see their avatars, so that isn't what the console showed.
- Light [guess]: the game keeps AvatarRenderer's defaults, whose values Microsoft's pages don't
  give. Ours comes from the upper left on the camera's side.
- Height [guess]: 1.7 m for the stand-in; an imported avatar's is measured. The game scales every
  avatar to 250 pixels, so it only shifts the figure slightly.
- tests/avatar.sh: stand-in, female, hidden, a made-up .glb and five files that must be refused (the
  program says why and uses the stand-in). No real 360sona export has been tried in this port.

## Controllers (src/input.c) [verified 2026-12-22 unless marked]
- Every controller and the keyboard together are player one: buttons held on any, each stick and trigger from
  the one pushing it furthest, rumble on all.
- Sticks and triggers go to the game as they are: ControlManager asks for GamePadDeadZone.None (0) and has its
  own thresholds, a quarter to hold and half way to press. (Until 2026-12-22 the port cut a dead zone out
  first, so a menu step took 62% of the stick's travel.) Triggers count as buttons past 30/255, FNA's value.
- Player one counts as disconnected, which pauses the game, when the controller last used is unplugged,
  even with others there (a handheld's own always is). Plugging one in, or using another or a key, ends it.
- A device SDL has no layout for is named in the log; gamecontrollerdb.txt in the data folder adds layouts.
- tests/pads.sh: input.c against SDL's virtual controllers (6,083 checks), then the pause, avatar and smoke
  routes played on one plugged in late beside a silent one: the same frames and draw calls as the routes
  handed straight to the game. tests/pads-live.sh: an Xbox 360 pad, a DualSense and a Switch Pro Controller
  made through /dev/uinput, so SDL finds them as it finds real ones: plug-in, every control, rumble (197
  checks). Every running program sees those presses: only for a PC nobody is using.
- Not checked: a controller in somebody's hands, Bluetooth, and SDL's own drivers for PlayStation and
  Switch pads (hidraw), which it prefers to Linux's when it may open the device.

## Steam Deck (tests/deck.sh) [verified 2026-12-22 on SteamOS 3.9.10 unless marked]
- Built in an Ubuntu 26.04 container, run on SteamOS itself: its FFmpeg has the same library versions.
- Eight runs headless on the Deck's graphics chip (smoke, pause, avatar male and female, error; three of them again
  through a virtual controller): the same state and draw calls as on a PC, whose runs match the original.
- Pictures against lavapipe's, five frames of the smoke route: 55 dB or better, no channel off by more than 7.
- In a hidden 1280x800 gamescope at 60 Hz: the picture is 1280x720 with 40 black rows above and below; 4,198
  frames at 59.86 a second, median 16.67 ms, 99% under 17.11. Two were over 25 ms: 210 ms at start-up and
  66 ms at the first frames of a level [guess: its pictures' first use]. Unpaced, a frame takes 0.53 ms.
- Started as a player starts it, music reaches the sound server, and it quits cleanly when told to.
- Not checked: Gaming Mode, the Deck's own buttons, screen and speakers, an OLED Deck's 90 Hz, battery use.

## Options screen (src/options.c, src/settings.c) [verified 2026-12-22 unless marked]
- The port's own, opened with Y where the game doesn't use it: the title, "Choose one" and the pause
  menu's list (game_options_ready). Drawn like the pause menu, over a darkened copy of the last frame
  (vk_snapshot).
- While it is open the game stands still: no update, no draw, no random numbers, the music paused. The
  buttons that close it stay hidden from the game until let go, or B would also leave the pause menu.
- The avatar's body type (game_avatar_male) stands in for the profile's; the game reads it as the baby's
  sex at the next restart and on the score screen.
- settings.ini holds what was chosen on the screen or with F11; the command line's choices are for one run
  and aren't saved. Unusable lines keep the defaults; the file is replaced in one step.
- tests/options.sh: the pause route with six visits gives the game the same 3,469 frames (state, random
  numbers, every draw call) as without; an avatar chosen on the screen looks the same as one started with;
  damaged and unwritable settings files. In a real window (a nested headless Wayland desktop) the
  display row switches between 1280x720 and the full 1920x1080 and the choice holds at the next start; no Vulkan
  validation errors.
- Not checked: how rumble feels on a real pad, and VSync's effect on a real monitor.

## Save file (src/save.c) [verified 2026-12-21]
- The original's SaveData.sav: Game1.optionSet as XmlSerializer writes it, in the user's folder
  (~/.local/share/babymaker-native/save/). An Xbox save should load as it is: only the line ends
  differ, and those are tested; no real Xbox save has been tried.
- tests/save.sh starts the reference and the port from the same file (none, played with awkward names,
  Windows line ends, reordered with unknown and missing elements, another version, truncated, a bad
  number) and plays to the restart that saves: every frame identical, the files left byte-identical.
- The port's own: it also saves when the player quits (the original only on Restart, so a score was
  lost by leaving from the score screen), but never before the save has been loaded; a damaged file is
  kept as SaveData.sav.damaged before starting afresh (the original just overwrites it); the file is
  replaced in one step; a failed write shows the original's error box with PC wording. High scores are
  entered as "Player" (the Xbox used the gamertag).
- Test runs have no save unless --save FILE names one.

## Physics (C, src/farseer/) [verified 2026-11-18 unless marked]
- The reachable subset of Farseer 2.1.2 ported to C11 (~3,400 lines with src/xmath.h): simulator,
  selective-sweep broad phase with the old .NET quicksort, distance-grid narrow phase, arbiters,
  revolute/angle joints, bodies, geoms, vertices, factories. File map, omissions, quirks kept and
  doubts: src/farseer/NOTES.md. API mirrors the C# names (public fields are struct fields;
  property setters with side effects are functions; OnCollision is a function pointer + user).
- tests/physcheck.sh runs one fixed scene (static slabs, six subdivided polygon boxes, revolute +
  angle joint, a mid-step callback that disables a geom and changes a mass, a remove/re-add, an
  impulse and a velocity write; 480 steps of 0.016) through the game's own Farseer in the reference
  (ref/PhysCheck.cs, --physcheck) and through the C port (tools/physcheck.c): **bit-identical**
  (850 lines: every body's position, rotation, velocities, arbiter count, every callback)
  [verified]. Both sides must run on the same PC (sin/cos come from its libm).
- Open [guess] items from the port: .NET Math.Max/Min NaN/-0 rules and the saturating float->int
  cast written from memory; a possible duplicate-arbiter path after a geom leaves the list
  (ported literally, not yet seen in a run). Full-game lockstep will exercise them.

## Prop tables (src/proptables.c)
- The 53 `Scene.PropGenerator.Create*(PhysicsOutfit)` methods (every prop and the baby) are data:
  no tables in our source (copyright). proptables_load(exe bytes) reads them at run time from the
  player's BabyMaker.exe: a .NET metadata reader (from our other XNA port, extended
  to size every table: TypeSpec, Constant, MethodSpec) and a symbolic IL interpreter that knows only
  what these methods use (newobj List/Vector2/Rectangle, Enumerable.Last, List.Add, ldc.i4*/ldc.r4
  bits, ldstr, ldnull, ldloc/stloc/ldloca.s + initobj Vector2, SpriteManager.GetSprite(4 args),
  RenderSprite.set_Origin, SceneRenderer.GetRand, PhysicsOutfit.Initialize). Any other opcode or
  call fails the load with method, IL offset and opcode [verified: a patched exe stops with
  "CreateBaby IL_00a7: opcode 0x26 (pop): unsupported"]. Lists are taken by Initialize argument
  position; shapes are checked (one mass, group and sprite per pass per part; 2 connections per
  joint). MassTypes/PhysicsJointType names come from the exe's metadata.
- tests/proptables.sh: build/proptables (tools/proptables.c) output vs tools/proptables_decomp.py's
  regex parse of the decompile: **identical** (53 methods, 2,771 lines, floats compared by float32
  bits), and the per-method summary matches our notes from the decompile (53/53)
  [verified 2026-11-23]. ILSpy's 925 distinct float literals are all shortest
  round-trip float32, so none disagreed with the IL bits.
- Facts [verified: the IL run]: every method has 2 passes (pass 0 bodypartsUpper, pass 1
  bodypartsGlow or null); every sprite gets exactly one Origin; every pos is default(Vector2);
  GetRand(-5, -5.5) appears once each in CreateFilledBed and CreateEmptyBed, as the depth of pass 0
  part 0 (PTMethod.rand_at keeps the call order for the shared generator). GetSprite and
  PhysicsOutfit.Initialize draw no random numbers [verified: no GetRand in SpriteManager.cs or
  PhysicsOutfit.cs].

## Reference build (ref/)
- ref/make-ref.sh: .NET SDK, ilspycmd, SDL3 3.4.18 + FNA3D + FAudio from
  third_party; decompiles the player's four assemblies; ref/patch.py edits them (every edit checked
  by count); builds ref/lib/{RefShim,FarseerPhysics,CharImportData,RenderLibrary}.csproj and
  ref/BabyMaker.Ref.csproj into work/ref-build/bin/babymaker-ref.
- Assemblies keep their names and versions so the content readers' type names in the XNBs resolve.
- ref/shim: RefCore (options, scripted pad, event log, fixed 166,667-tick clock in --test runs,
  RefSyncEvent for the physics handshake), GamerServices (one local profile on every pad, not on Live,
  trial off, avatar description from --avatar, avatar renderer draws nothing and logs), Storage
  (3.1-style, a folder), Media (music + sound events logged, deterministic music clock).
- ref/RefMain.cs: the harness (route, dump, fields file, draw hashes, shots) and RefGame (draws each
  test frame into its own 1280x720 render target: the off-screen GL surface stays at FNA's default
  800x480, which put the picture in the bottom-left corner) [verified: first smoke shots].
  Debug options: --texinfo ASSET (texture format, levels, texels; tests/texinfo.sh), --drawlist FRAME
  (every flushed sprite/text; tests/drawlist.sh).
- Tests: tests/ref-smoke.sh (route + shots), tests/ref-repeat.sh (determinism), tests/run-ref.sh
  (one run: off-screen, Mesa llvmpipe OpenGL, single-threaded, dummy audio). Route:
  tests/routes/smoke.route from tests/routes/make-smoke.py; dump fields: tests/fields.txt.
- Smoke-route timings [verified: first runs]: LoadingScreen pops at update 420, SplashScreen at
  765 (title claimable from then), the choose screen 156 updates after the claim, labour 392
  updates after choosing, contractions 407 updates, push prequel 157.
- Sorting [guess: the Xbox's .NET Compact Framework sorts like .NET Framework 2.0-4.0; CF's
  mscorlib not checked]: every List.Sort in the game goes through ref/shim/LegacySort.cs, the old
  median-of-three quicksort. Needed: Farseer's selective-sweep comparer is inconsistent for equal
  values (two "begin" stubs each claim to sort first), and modern .NET's introsort threw "IComparer.
  Compare() method returns inconsistent results" on the first air frames [verified]. The same sort
  also decides the draw order of equal-depth sprites. The C port implements this algorithm.
- Content: FNA loads the Xbox XNA 3.1 content as is (textures, fonts, sounds, songs' .xnb, the
  custom skeleton/costume readers) [verified: smoke runs load everything used on the route].
- Enum numbering: ILSpy printed XNA enums as numbers (3.1 numbering). Mapped by name in patch.py:
  PrimitiveType 3 LineStrip / 4 TriangleList / 1 PointList (4.0's 4 is PointListEXT), Blend 2/5/6
  (One/SourceAlpha/InverseSourceAlpha, now no-ops), TextureAddressMode 1. Buttons, Keys,
  PlayerIndex, MediaState, ButtonState, GamePadDeadZone mean the same in FNA [guess for the 3.1
  side: no 3.1 assembly here].
- 3.1 SpriteBatch.Begin(AlphaBlend, Deferred, None, M) -> 4.0 Begin(Deferred, NonPremultiplied,
  LinearClamp, DepthStencilState.None, CullCounterClockwise, null, M).

## Dead ends
- A separate physics call-trace replay (record the game's Farseer calls in the reference, replay
  them into the C physics): most game writes are public *fields* (LinearVelocity, drags, Geom
  friction/categories/CollisionEnabled, Joint Softness, OnCollision), some from inside collision
  callbacks mid-step, so a trace inside Farseer misses them and a field snapshot loses their order.
  Physics is checked by full-game lockstep instead, with per-body physics state in the dump.
- Threaded llvmpipe for hashed runs: its rasterizer threads race FNA's render-target read-back
  (random undrawn strips, different every run). tests/run-ref.sh sets LP_NUM_THREADS=0.
- Building the reference against modern .NET's List.Sort: crashes on Farseer's comparer (see Sorting).
- ILSpy without XNA references writes math `out` arguments as `ref` (150 calls fixed by patch.py)
  and XNA enums as numbers in 3.1 numbering; decompiling *with* FNA as the reference would print
  FNA's 4.0 enum names for 3.1 numbers (wrong meanings that look right), so we kept the numbers.
