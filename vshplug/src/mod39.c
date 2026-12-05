/* mod39: mod38 + THE BOOT COVER (2026-12-04). Bananafuzzbuddy, 12-04: "let's see if we can get the xmb to load even faster so when i
 * get back from a game or i login i don't see the old xmb at all, just ours". mod38's face came only after webMAN's "wait user"
 * (its user number every 3 s, then explore_plugin every 1 s: webftp_server.elf 1.47.48s 0x6f758 / 0x3534c, READ) and the face's
 * own start: the stock XMB was on the TV for seconds. mod39 is loaded EARLY (tools/step5.py install-early: no "wait user"),
 * waits for the sign-in itself and covers the TV with FREEZE V2 (mod38p4's rule) from the sign-in until the face is up.
 *   SIGN-IN  every 10 ms: VSH's settings object (0x73b120, made on first use by vsh.elf 0x48c784) must exist, and only then
 *            the user number is asked the way webMAN's "wait user" asks it (xsetting CC56EB2D's table + 0x30, this = the
 *            table; webftp_server.elf 0x6f768, READ). The module never makes that object from its thread.
 *   BUFFERS  before the sign-in, 0x60201104 every 2 ms (100 ms at most) until both display buffers have been seen ("boot
 *            bufs"); again at the cover if fewer than two were seen.
 *   COVER    signed in, every 2 ms: v = *0x731bd8 must be custom_render's (mod38p4's identity rule, cr_is), the mode word
 *            not 8, the fade float not above 0, no game, the buffer on the TV one of the two, a sane screen; then
 *            compare-and-swap v -> our no-op render, the mode word saved -> 0 (only when not 0). Two flips (or 60 ms) so a
 *            frame VSH had begun is out, then Prism's flat colour (0xff060a1a, lr/app ui.h VOID) into BOTH buffers, 64-bit
 *            stores, the visible part only; 0.1 s of looks (16 rows x 32 pixels, FNV-1a), a buffer that changed is filled
 *            again (4 times at most). Not yet custom_render's (or a dim, a fade): tried again 2 ms later. Fewer than two
 *            buffers, the buffer on the TV neither, an insane screen: no boot cover (the face over the XMB, mod38's).
 *   FACE     explore_plugin up (View_Find, every 10 ms with the cover on), then 0.5 s more if it came while we waited (the
 *            block is borrowed from the XMB's app container only after that: INFERRED guard), then mod38's face by itself.
 *            Its init (borrow, the app's font / lists / art, the bar, the disc, the pad) runs behind the cover; at its
 *            pause, settled and the screen sane, the boot cover is HANDED OVER: custom_render's render and the mode word go
 *            back by compare-and-swap while the drawing is paused, and the face draws its first frame. From there it is
 *            mod38 (its launch cover, its restores) unchanged.
 *   RESTORE  (the boot cover; CAS only, mod38p4's order, never over NULL or anybody else's) at the face's pause (1), the face
 *            not opened (2: every refusal), the time limit 15 s (3), stop (4: restore first, the thread ends 200 ms after),
 *            0x731bd8 changed by VSH (5), the mode word to anything but 0 or 8 (6), game mode (7), the user number back to
 *            nobody (8: then the sign-in is waited for again), L1 held on a pad after the sign-in (9: no face by itself; the
 *            L1 + R1 watch goes on). Looked at every 5 ms while on (mod38's cover_sleep). After 3 or 6 no boot cover goes in
 *            again; after 5 (VSH reloaded custom_render) or 8 it may (3 boot covers at most).
 *   L1       between the sign-in and the face, every 50 ms an ordinary read of each port: L1 down on a pad = skip the face
 *            this time ("hold L1 while signing in": the early script's "abort if L1" runs before anyone signs in).
 *   AFTER A GAME (VSH restarted, the module loaded again): the same path; the user is signed in at once, so the cover goes
 *            on as soon as custom_render's identity holds (frames the XMB drew before the module loaded cannot be helped).
 *            After a game that keeps VSH (the module stays: "xmb again"), mod38's path, no cover (NOT in this build).
 *   TIMELINE every event below is kept in memory (40 at most) and written as "t" lines after each face's first frame
 *            (and at the end): at= ms from module start, sys= ms since power-on (the time base; liblv2's
 *            sys_time_get_system_time is the time base scaled: liblv2.elf 0x56b4, READ).
 * Log, besides mod38's lines (mod39 for mod38):
 *       mod39 boot bufs n=.. fb0=.. fb1=.. polls=..             the display buffers seen
 *       mod39 boot on at=.. render=.. mode=.. flips=.. ctext=..    the boot cover: v; the saved mode; buffer flips seen
 *                                                               from the sign-in (or the start) to the CAS; text delta
 *       mod39 boot look c0=.. c1=.. first0=.. first1=.. fixes=..    0.1 s after the fill (2 ms looks)
 *       mod39 boot off at=.. why=.. render=.. sig=..             no boot cover at the face: 1 fewer than 2 buffers, 2 never
 *                                                               custom_render's, 3 a dim, 4 a fade, 5 the buffer on the TV
 *                                                               neither, 6 the screen, 7 a CAS found another value, 8 a
 *                                                               game, 9 L1
 *       mod39 boot end at=.. why=.. render=.. mode=.. held=..    why as RESTORE above; what each CAS found (mod38's codes)
 *       mod39 t at=.. sys=.. what=.. v=..                       the timeline: 1 start (v: user number, fffffffe = no
 *                                                               settings object yet), 2 signed in (number), 3 custom_render's
 *                                                               identity first true (0x731bd8), 4 boot cover on (flips), 5
 *                                                               explore_plugin up (1 = up when signed in), 6 a face begins (its
 *                                                               number), 7 the block (ret), 8 the app opened (err), 9 the bar
 *                                                               (n), 10 the disc (kind), 11 the pad (taken), 12 paused and
 *                                                               settled (steps), 13 the face's first frame drawn (number), 14
 *                                                               boot cover ended (why), 15 signed out (number), 16 a game ended
 *                                                               (module kept), 17 the XMB again after it (half seconds), 18 L1
 *                                                               held: no face, 19 the face's own buffers fewer than two: the
 *                                                               boot's lent (n seen), 0 events lost (n)
 *
 * mod38's header:
 */
/* mod38: mod37 + THE LAUNCH COVER (2026-12-03). Bananafuzzbuddy, 12-03: "when we select a game we can cut out it going back to
 * original xmb entirely so it looks like it launches straight from our xmb". mod37 closed the face, let the XMB draw again and
 * then started the game through it: the XMB was on the TV from the face's close to the game (0.8 s .. several seconds).
 * mod38 keeps the face's LAST FRAME on the TV instead, by FREEZE V2 (mod38p2 .. mod38p4; mod38p4 on the E01 at 21:48, seen by
 * Bananafuzzbuddy: "it did it, checkerboard, then fat navy"): custom_render_plugin's render in 0x731bd8 is swapped for a no-op of ours
 * and the clear-mode word 0x6fb080 is held at 0, so VSH draws and clears nothing in either display buffer.
 *   WHICH STARTS  every start the face makes of a GAME or an APP: Cross on a game (AWAY_LAUNCH: webMAN's /play.ps3, or the
 *            Prism app through the XMB's app icon), Cross on the disc tile with a PS1 / PS2 / PS3 game disc (AWAY_DISC), Cross
 *            on an installed app in the bar (AWAY_XMB, kind 2). NOT covered (the XMB is where they go): a film disc (its
 *            player is a view of the XMB's), the bar's fixed items and webMAN's folder (they open IN the XMB).
 *   BUFFERS  at every face's open, before the drawing is paused, 0x60201104 is read every 2 ms (100 ms at most) until both
 *            display buffers have been seen ("cover bufs"). Fewer than two: no cover for that face's start.
 *   COVER    at the close, the drawing still paused, the block still here: the last frame is already in the buffer on the
 *            TV (for a game: the app's "STARTING <name>" screen, mod30); the canvas holding it is scaled once more into the
 *            OTHER display buffer (face_app_rescale: the same pixels, not drawn again). Then, as mod38p4: v = *0x731bd8 must be
 *            custom_render's by layout and code (toc - v == 0x8df8, desc.code inside 0x10000..0x10000000, its first 8 words
 *            the render entry's), the mode word not 8 (a dim), the fade float not above 0; compare-and-swap v -> our no-op,
 *            then the mode word saved -> 0 (only when it was not 0). Anything else: no cover ("cover off why="), the start as
 *            mod37's (the XMB shows, the old behaviour).
 *   HAND-OVER the drawing is continued; for 0.2 s both buffers are looked at every 2 ms (16 rows x 32 pixels, FNV-1a). A
 *            frame the RSX still had queued from before the pause would draw the XMB into one of them: that buffer gets the
 *            canvas scaled into it again (4 times at most) and the log says so ("cover resume"); only then the block goes back
 *            (mod37 gave it back BEFORE continuing; with a cover it is held 0.2 s longer). Then the pad back and the start,
 *            issued exactly as mod37 issues it.
 *   RESTORE  by compare-and-swap only, mod38p4's order: 0x731bd8 ours -> v (NULL or anybody else's is left), then the mode
 *            word 0 -> the saved one (anything else is left, and so is a mode word VSH changed during the cover: after a dim
 *            VSH itself leaves 0). On whichever comes first: game mode (GetCurrentRunningMode
 *            not 0); the start not issued (mod37's codes: the request, webMAN's send, the XMB's item browser, the disc gone);
 *            the time limit COVER_LIMIT (20 s from the cover: webMAN's own waits for a PS3 game, /dev_bdvd 15 s and its
 *            rounds, plus a gameboot); module stop (the restore first; the thread ends 200 ms after it at the earliest); VSH
 *            changing 0x731bd8 itself, or the mode word to anything but 0 or 8; a new face. A dim (mode 8) or a fade (the
 *            float above 0) during the cover: VSH's values are left alone and logged, our no-op stays (the dim darkens the
 *            frozen frame; a dialog under it is not shown until the restore: the time limit bounds that).
 *   WHILE ON every wait of the module's is cut into 5 ms steps; after each the three words and GetCurrentRunningMode are read.
 * Log, besides mod37's lines (mod38 for mod37); at= is ms from the START press (the Cross):
 *       mod38 cover bufs n=.. fb0=.. fb1=.. polls=..      at every face's open: the display buffers seen (offsets)
 *       mod38 cover on at=.. kind=.. render=.. mode=.. ctext=..   kind 1 a game, 2 the disc, 3 an app; v; the saved mode;
 *                                                           custom_render's text delta (code - 0xbc4578)
 *       mod38 cover off at=.. kind=.. why=.. render=.. sig=..     no cover: 1 fewer than 2 buffers, 2 not custom_render's,
 *                                                           3 mode 8, 4 fade, 5 the buffer on the TV is neither, 6 the canvas
 *                                                           did not scale, 7 a compare-and-swap found another value
 *       mod38 cover resume c0=.. c1=.. first0=.. first1=.. fixes=..   the 0.2 s after the drawing went on: changes seen per
 *                                                           buffer (0 = buffer on the TV at the close, 1 = the other), the first
 *                                                           (in 2 ms looks), the buffers scaled again
 *       mod38 cover chg at=.. what=.. old=.. new=..       VSH changed 1 0x731bd8, 2 the mode word, 3 the fade float (24 at most)
 *       mod38 cover game at=.. mode=..                    game mode seen
 *       mod38 cover end at=.. why=.. render=.. mode=.. held=..    why: 1 game, 2 the start not issued, 3 the time limit,
 *                                                           4 stop, 5 0x731bd8 changed, 6 the mode word changed, 7 a face; what
 *                                                           each compare-and-swap found (ours = given back; mode ffffffff = not
 *                                                           ours to give back, fffffffe = VSH changed it during the cover:
 *                                                           left); held ms
 *
 * mod37's header:
 */
/* mod37: mod36 + EVERY CONTROLLER, NOT PLAYER 1 ONLY (2026-12-02). Bananafuzzbuddy, 12-02 (a DualShock 3 on Bluetooth and a
 * DualShock 4 on a cable): "if you are in our custom xmb and you are trying to control it with any controller that is not
 * player 1 it wont work". mod36 read port 0 only: the face's own reads used port 0's handle, the watcher called
 * cellPadGetData(0) only, and "no pad" meant "no pad on port 0".
 *   THE XMB'S OWN CODE (vsh.elf, tools/vshdis.py, 12-02; webMAN's VSH menu / sLaunch MyPadGetData agree): a port's record
 *            at manager + 0x104 + port * 0xE8, its FIRST word the handle; the byte at manager + 4 + port is 1 when a pad is
 *            there. src/pad37.h (inlined below) has the details.
 *   FACE     every port with a pad is read each frame. A read that brings data sets THAT port's buttons; "nothing new"
 *            keeps that port's own last; an error or no pad: that port adds nothing. The face's buttons = the OR of the
 *            ports' (any pad moves it). "No pad" only when no port has one. The pad is taken through the first port whose
 *            ordinary read works and given back as before (one flag byte).
 *   COMBO    L1 + R1 held on ONE pad, in the face (closes it) and at the XMB (opens it). A combination split over two pads
 *            (L1 on one, R1 on another) is two people's buttons: it counts nowhere.
 *   WATCHER  cellPadGetData(k) for k = 0 .. 6, each port with its own count; a port with no pad (or whose read fails)
 *            forgets only its own; PAD_IS_OFF (somebody else's menu has the pad) on any port: hands off, every port.
 *   NOT KNOWN: whether a read of ours takes a report away from the XMB's own read of the same port. The XMB's library
 *            keeps no copy (vsh.elf 0x61e694 / 0x61df00: a read that brings nothing returns len 0 to its caller), so if
 *            the kernel hands each report out once per handle, the watcher's 20 reads a second on ports 1 .. 6 do to
 *            those pads what mod15 .. mod36's reads have done to port 0 since 11-26. Nothing in the logs shows either way.
 * Log, besides mod36's lines (mod37 for mod36):
 *       mod37 pads seen=.. pressed=.. last=.. id=..    after every face's "away": the ports (bits) that answered at the
 *                                                     last read, those that pressed a button during the face, the last
 *                                                     to press (7 = none), and that port's record + 4 (0 = none)
 *       mod37 combo port=..                            the port whose L1 + R1 opened a face at the XMB
 *       mod37 near held=.. state=.. port=..            as mod36's, with the port
 *
 * mod36's header:
 */
/* mod36: mod35 + THE DISC IN THE DRIVE AS HOME'S FIRST TILE (2026-12-01). Bananafuzzbuddy, 12-01: "make the disc a full slot like the
 * ps1 ps2 psp and ps3, but only have it appear if there is a disk in there"; their choices: the slot FIRST, before PS1; for
 * games AND films (PS1 / PS2 / PS3 game discs, Blu-ray / DVD video); Cross on it starts the disc the way the XMB's own disc
 * icon does (a film: the console's own player). Why: with Guitar Hero II in the drive the face showed no way to play it
 * (the face shows only the app's last GAMES_LIST, which holds a disc only if it was in at the app's last scan).
 *   LOOK     Cobra's own system call 8 (webMAN-MOD cobra/syscall8.h): 0x7020 = the real, effective and fake device types
 *            (Cobra 8.5 storage_ext.c: real is set by the drive's insert event, cleared by its eject), 0x7023 = the disc
 *            emulation state (an image mounted: the XMB's disc item IS THE IMAGE, /dev_bdvd its files). Once when the face
 *            opens, then once a second while it is up (two system calls); the disc's files only when it is new and only
 *            with no image mounted: PS3 /dev_bdvd/PS3_GAME/PARAM.SFO (TITLE_ID, TITLE), PS1 / PS2 /dev_bdvd/SYSTEM.CNF
 *            (the serial: the face's art and the app's title list name it), a film's own file (BDMV/index.bdmv,
 *            BDAV/info.bdav, VIDEO_TS/VIDEO_TS.IFO, AVCHD/BDMV/INDEX.BDM). A file that does not open is simply not
 *            known: the tile says "PS2 disc" etc. (12-01: no readable /dev_bdvd was seen with a PS2 disc in). A CD that is
 *            neither (music, data) and a BD / DVD with no film on it get no tile. A Cobra call that fails, or a type or
 *            an emulation state Cobra 8.5 never gives: no disc known, no tile (12-01, the coordinator).
 *   TILE     face_app_disc (face/face_app.c -> lr/app/src/screens.c's FACE_DISC block, face-only): HOME's FIRST tile while
 *            a disc is there; it goes at the first look that finds the drive empty (within a second).
 *   CROSS    on the disc's tile: the drive is looked at again at once; gone or another disc: the tile follows, the note
 *            line says so and the face stays. Else the face closes as for a start (how 9).
 *   START    once the face has closed and the XMB draws and hears: an image mounted: webMAN's /mount.ps3/unmount (its
 *            do_umount_iso: a fake eject, the image unmounted, a fake insert of the real disc), Cobra asked every 0.25 s
 *            until it emulates nothing and a disc is in (10 s at most). Then the disc must have been seen in the drive
 *            4 s (the XMB lists a disc only some time after it went in); a PS3 disc's PARAM.SFO must open (10 s at most;
 *            webMAN waits 15 s for /dev_bdvd); then, by what is in the drive NOW: close_all_list, focus_category game,
 *            focus_segment_index seg_device (PS1 / PS2 / PS3), or focus_category video and seg_bdmav_device /
 *            seg_dvdv_device / seg_avchd_device (webMAN-MOD vsh.h exec_xmb_item: the same segments, from the XMB's own
 *            category_game.xml / category_video.xml); right before exec_push the drive is looked at once more: no disc,
 *            an image, or another kind: NO exec_push (a bare exec_push presses whatever is under the cursor). A film is
 *            watched (BACK: its player's view comes and goes, then Prism). A start that did not happen: Prism again by
 *            itself, saying so.
 * Log, besides mod35's lines (mod36 for mod35):
 *       mod36 disc kind=.. real=.. eff=.. emu=.. ret=..   at every face's open and at every change: the tile's kind
 *                                                        (face_app.h FACE_DISC_*), Cobra's three answers, its error
 *       mod36 disc name id=<id> title=<title>            a disc's name read (printable ASCII; others '?')
 *       mod36 disc chosen kind=.. hidden=..               Cross on the tile, the same disc there
 *       mod36 disc out kind=..                            Cross on the tile, the disc gone or changed: the face stays
 *       mod36 disc unmount sock=.. conn=.. sent=..        webMAN asked to unmount the image
 *       mod36 disc ready polls=.. real=.. eff=.. emu=..   Cobra after the unmount
 *       mod36 disc start kind=.. waited=..                the kind pressed (what is in the drive now); 0.1 s waited
 *       mod36 disc gone at=.. kind=..                     NOT started: at 2 the unmount, 3 the look before the commands,
 *                                                         4 the look before exec_push
 *       mod36 xmb item=.. ret=..                          the commands, as the bar's
 *
 * mod35's header:
 */
/* mod35: mod34 + THE BACKDROP'S MOVING PART ON EVERY DRAWN FRAME (2026-11-30). mod34 on the console (18:51-19:02,
 * lr/vshplug/console_logs/2026-11-30_mod34_console.txt): the cadence fix worked (frame 53.6 -> 37.0 ms on HOME), and Bananafuzzbuddy:
 * "the background of Mod34 looks so laggy ... Everything is smooth, but the background": its moving part changed once
 * every 6 drawn frames (~222 ms). mod35:
 *   - FRAME: the backdrop is screens.c's every-frame path, the app's own (BACKDROP_EVERY 1): the still layer copied from
 *     its cache, then the moving part, every drawn frame; no whole-backdrop cache (3.7 MB less of the block)
 *   - PATH: every face on ui.c's bit-exact fast paths (path=1; mod32's old / fast alternation dropped: both measured on the
 *     console by mod32-34). ui.c's ctri has new fast paths (mod35): no float <-> int round trips per row, conversions in
 *     sets, a branch-free blend where a span needs no clamp; face/minilibc2.c copies 64 KB or more INTO THE FACE'S HEAP with
 *     dcbz (whole destination lines only) and dcbt
 *   - the log as mod34's: "parts bg copy=" is now the still's copy (every frame but the first), "full=" the moving part
 *     (and the first frame's still drawing)
 * Cost model (lr/vshplug/tests/ppu_cost.py ..., fitted to the console's part times, held-out HOME parts within -3..+5 %):
 * HOME ~31 ms a frame with the old copy, ~27-29 if dcbt lands (mod34: 37.0 / 34.4).
 *
 * mod34's header:
 */
/* mod34: mod33 + the FACE LAG FIX (2026-11-29). mod32 on the console (22:47, lr/vshplug/console_logs/2026-11-29_mod32_console.txt):
 * frame 53.3 ms, ui 40.0 of which the backdrop drawn WHOLE 20.5 ms a frame: 736 whole redraws in 1472 frames, ~41 ms each,
 * because screens.c's "every 6" counted the face's frame number, which is clock time (1/60 s): at 53 ms a frame that came
 * round every 2nd frame. The fix is in the app's lr/app/src/screens.c backdrop() (every 6 DRAWN frames; the still layer
 * drawn once and copied under each whole redraw, the same pixels); this file is mod33.c but for its name, its header and
 * one log line. mod32's parts and path lines stay: the console's next run measures the result directly.
 * Log, besides mod33's lines (mod34 for mod33), after "parts n":
 *       mod34 heap used=..                            the face's heap at its top (bytes of the 16 MB block: face/minilibc.c),
 *                                                     with the canvas, the backdrop's cache and the still layer's (3.7 MB each)
 *
 * mod33's header:
 * mod33: mod32 + the XMB bar's DYNAMIC Game items (2026-11-29; lr/re_notes/xmb_bar_dynamic_2026-11-29.md section 5 and
 * BANANAFUZZBUDDY'S DECISIONS; Bananafuzzbuddy: "Do #2"): webMAN's "webMAN Games" folder and the installed apps in the bar's Game category,
 * openable. What mod32 does, mod33 does the same; besides:
 *   PACK     BAR2_PATH first: re/tools/xmb_bar_pack.py v2's PXB2 (face/face_bar.c face_bar_load2), PRIVATE as before.
 *            When it does not load (any reason, "bar2 n=" says which), mod28's BAR_PATH (PXB1) as before. mod28-mod32 read
 *            only BAR_PATH and only PXB1: they never see the new kinds.
 *   KINDS    what Cross opened (face_bar_chosen2), once the face has closed and the XMB draws and hears:
 *              0 a fixed item: close_all_list, focus_category <cat>, focus_segment_index <seg>, focus_index <key>,
 *                exec_push (mod28's, webMAN's pauses); seg is now the root row's KEY (PXB2); the BACK watch as before
 *              1 a folder (webMAN Games): close_all_list, focus_category <cat>, focus_segment_index <seg>, exec_push,
 *                no focus_index (webMAN's exec_xmb_item, pauses 150 / 100 / 300); no BACK watch (it opens IN the XMB)
 *              2 an installed app: its folder name (the item's arg) is copied out of the pack BEFORE the block goes
 *                back; then a request file left over is deleted (the app would start its game), /app_home/PS3_GAME is
 *                mapped to /dev_hdd0/game/<arg> (mod30's map, Cobra system call 35) and the XMB presses its app icon
 *                (mod30's app_xmb_start); the map refused: webMAN's /play.ps3?<arg>. No watch.
 *            An app whose EBOOT.BIN is gone is not shown (face_bar.c).
 * Log, besides mod32's lines (mod33 for mod32):
 *       mod33 bar2 n=..                               PXB2's categories, or < 0 (no file -1, not PXB2 -2, short -4)
 *       mod33 bar n=..                                the bar used: bar2's count, else BAR_PATH's (PXB1), as before
 *       mod33 unreq ret=..                            kind 2: the request file deleted (0), or not there (80010006)
 *       mod33 launch type=00000200 ...                kind 2 with the map refused: webMAN's /play.ps3?<arg>
 *
 * mod32's header:
 * mod32: mod31 + the LAG PROBE (2026-11-29). On the console mod31's face takes ~53 ms a frame (frames avg 0x410236 ticks
 * at 79.8 MHz); its split says ui (the app's CPU drawing) 40.5 ms, bar 1.0, scale 11.9. The same drawing takes ~3 ms on
 * the PC, and nobody knows WHICH part of ui costs the 40 ms on the PPU. What mod31 does, mod32 does the same; besides:
 *   PARTS    every face times the app's drawing by part (face_app_parts = 1: ui.c's ui_parts on this module's time
 *            base): each TOP-LEVEL primitive's ticks, calls and pixels visited, by kind (face/face_app.h FACE_PART_*);
 *            a primitive another one calls counts in the outer one (the backdrop's whole redraw holds its clear, quads
 *            and prisms). Logged after "split".
 *   PATH     every face draws with ONE of two code paths, in turn: the 1st, 3rd ... face the old code (path=0), the
 *            2nd, 4th ... ui.c's bit-exact fast paths (path=1, face_app_fast: floorf / ceilf without float <-> int
 *            conversions, fminf / fmaxf inline, the blend in two multiplies, flat spans with s * w once, the covers'
 *            filter by texel column, ui_clear two pixels a store; the SAME pixels, proven on the PC: HANDOFF mod32).
 *            So one sitting measures both: open, look, close, open again. The turn is counted per face that borrows.
 * Log, besides mod31's lines (mod32 for mod31), after "split", every value but n's an average a frame:
 *       mod32 parts path=.. rect=.. tri=.. tex=.. text=..     ticks; path 0 = the old code, 1 = the fast paths
 *       mod32 parts bg clear=.. copy=.. full=.. rest=..       ticks: ui_clear, the backdrop copied from its cache, the
 *                                                             backdrop drawn whole; rest = ui - the seven (screens.c's
 *                                                             own work: layout, sines, the icons' 3D maths ...)
 *       mod32 parts px rect=.. tri=.. tex=.. text=.. full=..  pixels visited
 *       mod32 parts n rect=.. tri=.. tex=.. text=.. full=..   top-level calls IN THE WHOLE FACE (totals; full = the
 *                                                             backdrop's whole redraws)
 *
 * mod31's header:
 * mod31: mod30 with ONE behaviour change (2026-11-29): a PSP game in the Prism app's lists goes through the app
 * (FACE_TYPE_APP | P_PSP: the request, the path map, the XMB's app icon, as mod30 does for a card's game), even when
 * webMAN lists the same file. On the console (11-29) mod30 sent Spider-Man 3 (USA) on /dev_hdd0/PSPISO to webMAN
 * ("launch type=00000004 ... sent=00000036": GET /play.ps3/dev_hdd0/PSPISO/Spider-Man+3+(USA).iso), twice, and
 * nothing started: webMAN knows only Sony's PSP launchers, and the app's own table (/dev_hdd0/tmp/prism_psp_launch.txt,
 * ppsspp=2) starts that game with PPSSPP. The change is in face/face_shim.c (face_games_from_lists); this file is
 * mod30.c but for its name. A PSP game only webMAN lists still goes to webMAN; the other platforms are as in mod30.
 * Log: mod30's lines, with mod31 for mod30.
 *
 * mod30's header:
 * mod30: mod28 + a shorter, quieter start of a game only the app can start, and a faster frame (2026-11-28).
 * Bananafuzzbuddy (mod28 on the TV, 17:4x): "I started the sd card game and it brought me back to the xmb then launched the prism
 * app then launched the game. Instead of seeing the old xmb I want it to be seamless almost like I was already in the
 * app without knowing it." The XMB cannot be hidden yet (mod29: the paf hook point is not called at the XMB), so:
 *   - LAST FRAME: for every start, the face's last frame is the app's own loading screen "STARTING <name> One moment"
 *     (face_app_starting: screens.c progress_draw), and the app (lr/app main.c, 0.85.2) opens on that same screen.
 *   - REQUEST: a fourth line, the name the face showed (the app's start screens say it; 0.85.1 ignores it).
 *   - START WITHOUT webMAN: instead of webMAN's /play.ps3?PRSM00001 (set_app_home, then a 1 s sleep, then the XMB's
 *     commands), the module maps /app_home/PS3_GAME to Prism's folder itself (Cobra's path map, system call 35, as
 *     webMAN's set_app_home: unmap /app_home and /app_home/PS3_GAME, then map), and presses the XMB's app icon itself
 *     (close_all_list, focus_category game, focus_segment_index seg_gamedebug, exec_push: webMAN's exec_xmb_item for
 *     APP_GAME, its waits; webMAN-MOD include/init/vsh.h 205-279). If the map is refused: webMAN's /play.ps3 as mod28.
 *     The XMB is seen from the face's close to its own launch fade (mod28: plus webMAN's second and its HTTP).
 *   - FRAME: the backdrop's whole picture is redrawn once every BACKDROP_EVERY 1/60 s and copied between (screens.c
 *     ui_backdrop_every via face_app_backdrop), and face_scale writes each screen row in 64-bit stores. mod28: 52 ms a
 *     frame on the console (ui 35, scale 16).
 * Log, besides mod28's lines (mod30 for mod28):
 *       mod30 final ret=..                            the last frame drawn (0) or not (-1)
 *       mod30 map un1=.. un2=.. map=..                the three path-map calls (0 each = done)
 *       mod30 xmb item=.. ret=..                      as the bar's: 1 close_all_list .. 4 exec_push (the app's icon)
 *
 * mod28's header:
 * mod28: mod27 + the XMB's own categories and items in the header of HOME (Bananafuzzbuddy, 2026-11-27, the red box; the plan and
 * webMAN's command sequence: lr/re_notes/xmb_bar_plan_2026-11-27.md). What mod27 does, it does the same; besides:
 *   BAR      face/face_bar.c, from BAR_PATH (re/tools/xmb_bar_pack.py: the console's own icons and strings, private,
 *            installed beside the module). Without the file the face is mod27's (log "bar n=-1").
 *   OPEN     Cross on a bar item (or on a category with no fixed items): the face closes as for a start (the release
 *            wait, the block back, the XMB draws and hears), then the XMB is told, through its item browser's command
 *            function (explore_plugin interface 1, entry 6, as mod13 / webMAN's exec_xmb_item): close_all_list,
 *            focus_category <cat>, focus_segment_index <seg>, focus_index <key>, exec_push (the item), with webMAN's
 *            pauses. A category alone: close_all_list, focus_category.
 *   BACK     after an item: when one of the XMB's busy views (System Settings, the browser ...: xmb_state VIEW_UP) has
 *            come within OPENED_WAIT and gone again, Prism comes back by itself (Bananafuzzbuddy's decision, 11-27). If none
 *            came (a folder opened IN the XMB), L1 + R1 brings Prism back. Any face (L1 + R1, or the one after a game)
 *            ends the watch, and every watch starts from nothing (11-28, the stand-in's world G).
 *   LISTS    (11-28, Bananafuzzbuddy: "it says there are no PS3 games though and only 1 ps1 game") the app's own lists
 *            (LIST_PATH, written by the app after every scan) beside webMAN's: every game the app has. A game webMAN
 *            lists by the very same file starts through webMAN as before; any other (a card's, an exFAT volume's)
 *            goes to the app: REQ_PATH is written (lr/app main.c START_REQ, which the app reads once, at its start)
 *            and webMAN starts Prism (/play.ps3?PRSM00001: the app_home icon, webMAN-MOD pad_combo_play.h).
 *            Without the app's lists the face is mod27's, webMAN's games only.
 *   TILES    HOME shows PS1 PS2 PSP PS3 only (Bananafuzzbuddy: Memory Card and Settings "only be accessible in the app").
 * Log, besides mod27's lines (mod28 for mod27):
 *       mod28 bar n=..                                the pack's categories, or < 0 (no file -1, not a pack -2 ...)
 *       mod28 xmb item=.. ret=..                      each command: its number (1 close_all_list .. 5 exec_push), ret
 *       mod28 xmb back view=.. waited=..              Prism again after the item's view went (view 0: none came)
 *       mod28 lists n=.. via=..                       games from the app's lists (ffffffff: not read), how many go to the app
 *       mod28 split ui=.. bar=.. scale=..             a frame's time, averaged (time base ticks): the app, the bar, the x1.5
 *       mod28 req ret=.. bytes=..                     the request for the app (before /play.ps3?PRSM00001)
 *
 * mod27's header:
 * mod27: the face with the Prism app's own screens (PLAN_APP_LOOK.md phase 3, 2026-11-27). Bananafuzzbuddy, 11-27: "I want our
 * custom XMB to look and work the exact same way as the app"; "or can we integrate the two to save memory?".
 *
 * mod23's life is kept: the face at loading and after a game (by itself, with no pad too), L1 + R1 at the XMB, the
 * away file, the marker, the release wait, webMAN asked only after the XMB draws and hears again. What changes:
 *
 *   MEMORY   a face borrows 16 MB from the XMB's "app" memory container (vsh E7C34044(1), as webMAN's sLaunch does;
 *            mod25 / mod26 on the console) and gives it back when it closes. Not borrowed: "not opened stage=6".
 *   SCREENS  the app's own HOME, lists, search, covers, LAST PLAYED (lr/app/src ui.c, screens.c ..., unchanged) over
 *            that block (face/face_app.c), drawn into the app's 1280 x 720 canvas every frame and scaled x 1.5 into the
 *            XMB's buffer while it is paused. The pad goes to the app as its own buttons (face/face_pad.c). Its font
 *            atlas is a file: FONT_PATH, installed beside the module (tools/step5.py). The app's frame counter runs on
 *            the timebase, so its animations keep their speed however long a frame takes.
 *   RESET    everything of the app's that points into the block goes back to load time when the face closes
 *            (face/face_reset.c: src/mod27.ld groups those files' writable data).
 *   START    Cross on a game: the app says DO_START. While L2, Circle or an arrow is down (webMAN cancels a start then:
 *            sticky L2, Bananafuzzbuddy 11-27) the face stays and says so on the app's note line, up to 60 s; a new Circle press
 *            takes the start back. Then the 1 s release wait, the block back, the XMB draws and hears, webMAN is asked
 *            for the game's path (/play.ps3, as mod23), and the app's played file counts it (LAST PLAYED).
 *   QUIT     Circle on HOME (the app's "Quit"): back to the XMB (away how=7).
 *   AWAY     a prism_xmb_away that is there when the module LOADS is a leftover (a bench run never lasts across a
 *            restart: twice on 11-27 a frozen run left it, and no face came until it was deleted). It is ignored until
 *            the module has once seen it gone; after that it counts as in mod23. ("away left over" in the log.)
 *   NOT YET  MEMORY CARD and SETTINGS (they say "in the Prism app"), Square / Select on HOME, sizes.
 *
 * Log, besides mod23's lines (with mod27 for mod23):
 *       mod27 reset data=.. bss=..                    at start: the app's data saved (bytes), its bss (bytes)
 *       mod27 borrow ret=.. addr=.. cont=..           the block
 *       mod27 app font=.. art=.. records=.. games=.. err=..
 *       mod27 frames n=.. avg=.. max=.. first=..      timebase ticks (79.8 MHz) per frame, drawn and scaled
 *       mod27 free ret=..                             the block given back
 *       mod27 launch type=.. sock=.. conn=.. sent=..
 *       mod27 away left over                          at loading (see AWAY)
 */
#define PLUGIN_NAME "mod39"
#define PLUGIN_WORKER_STACK 0x10000
#include "plugin.h"

typedef long long s64;
typedef unsigned short u16;
typedef unsigned char u8;
#include "screen.h"
/* ---- src/pad37.h, inlined by build/mk_mod37.py (mod37's pad code; its known-bad plants are replacements here) ---- */
/* pad37.h (mod37, 2026-12-02): src/pad.h for EVERY controller, not port 0 only. Bananafuzzbuddy 12-02 (a DS3 on Bluetooth and a DS4
 * on a cable): "if you are in our custom xmb and you are trying to control it with any controller that is not player 1 it
 * wont work". pad.h read port 0's handle only.
 *
 * The XMB's own code (ref_private/vsh/vsh.elf, tools/vshdis.py; 12-02): cellPadGetData (0x61b06c) tests the flag byte, then
 * 0x61b90c(manager, port, data) takes the lock at manager + 0x7708, refuses port > 0x7E (0x80121102), finds the port's
 * RECORD at manager + 0x104 + port * 0xE8, requires the CONNECTED byte at manager + 4 + port to be 1 (else 0x80121107, no
 * device), and 0x61e694(record, data) loads the HANDLE from the record's FIRST word (0: 0x80121101) and makes system call
 * 502 (handle, 2, data + 4, 0x80). webMAN's VSH menu and sLaunch read ports 0..7 with the same stride and the same first word
 * (0xFF for the 2). The PS3 takes 7 controllers (the SDK's CELL_PAD_MAX_PORT_NUM 7): ports 0..6 are read here.
 *
 * What changes against pad.h:
 *   pad_find   PAD_NO_PAD only when NO port 0..6 has a pad (connected byte 1 and a handle); else PAD_OK
 *   pad_take   the first port with a pad whose ordinary read works; once the flag is 0 that port must answer "off"
 *   pad_read   every connected port, its own record (looked up again each read: a pad may come or go): above 0 = its own new
 *              state; 0 = nothing new, it KEEPS its own last state; an error or no pad: that port adds nothing (0). The
 *              face's state = the OR of the ports' states; one port's error never clears another's buttons
 *   pad_give   the flag back to 1, then the ordinary read of each port with a pad: 0 at the first that works (the XMB
 *              hears again), else the first port's error (no pad on any port: port 0's answer, as pad.h)
 *   pad_port_id the word at the port's record + 4, for the log: the XMB compares it with 0x054C03D5 (vsh.elf 0x61dc48),
 *              so most likely the device's USB vendor << 16 | product (054C = Sony). A claim until a console log shows a
 *              DualShock 3 as 054C0268.
 * The L1 + R1 test per pad is the module's (mod37.c combo_pad): a combination split over two pads is two people's buttons,
 * not the combination.
 * Every pad.h rule stays: the one flag byte, 0 or 1; pad_give always after pad_take; no pointer followed before it is seen
 * to point into the XMB program; the manager's words only read. */
#ifndef PAD_H
#define PAD_H

#include "plug_util.h"

extern u64 cellPadGetData(u32 port, void *data);
extern const u32 __slot_cellPadGetData;         /* after loading: address of the exporter's { code, toc } */

#define PAD_VSH_LO      0x00010000u     /* the XMB program's own image: code from 0x10000 ... */
#define PAD_VSH_CODE_HI 0x006c0000u     /* ... data after it ... */
#define PAD_VSH_HI      0x00800000u     /* ... all of it below this. Plugins are loaded far above. */

#define SC_HID_MANAGER_READ 502
#define PAD_IS_OFF          0x80121104u
#define PAD_NO_DEVICE       0x80121107u
#define PAD_SETTLE_USEC     50000       /* after the flag changes: a read the XMB had already begun is over by then */
#define PAD_WORDS           33          /* 132 bytes: s32 len, u16 button[64] */
#define PAD_NEAR            0x200000u   /* how far from VSH's toc a VSH data address may lie */
#define PAD_PORTS           7           /* ports 0 .. 6: the PS3's seven controllers */
#define PAD_RECORD(m, k)    ((m) + 0x104u + (u32)(k) * 0xE8u)  /* vsh.elf 0x61b90c: the port's record; its first word the handle */
#define PAD_CONNECTED(m, k) ((m) + 4u + (u32)(k))              /* vsh.elf 0x61b9b4: 1 = a pad on that port */

/* The two digital words as one value: button[2] << 16 | button[3]. */
#define PAD_SELECT   0x00010000u
#define PAD_START    0x00080000u
#define PAD_UP       0x00100000u
#define PAD_RIGHT    0x00200000u
#define PAD_DOWN     0x00400000u
#define PAD_LEFT     0x00800000u
#define PAD_TRIANGLE 0x00000010u
#define PAD_CIRCLE   0x00000020u
#define PAD_CROSS    0x00000040u
#define PAD_SQUARE   0x00000080u
#define PAD_L2       0x00000001u
#define PAD_R2       0x00000002u
#define PAD_L1       0x00000004u
#define PAD_R1       0x00000008u

struct pad {
	u32 obj, mgr, handle;           /* the XMB's pad object, its manager, the first connected port's handle */
	u32 state;                      /* the OR of the ports' states as last read */
	u32 good, lasterr;              /* reads that brought data; the last error */
	u32 data[PAD_WORDS];
	u32 port[PAD_PORTS];            /* each port's own state */
	u32 seen, pressed, last;        /* ports with a pad at the last read (bits); ports that pressed since the take; the last */
};

enum { PAD_OK = 0, PAD_NOT_LINKED, PAD_NOT_A_LOAD, PAD_OBJ_FAR, PAD_ALREADY_OFF, PAD_BAD_MANAGER, PAD_NO_PAD, PAD_READ_FAILS, PAD_NOT_LET_GO };

static const char *const pad_why[] __attribute__((unused)) = {     /* mod37: inlined into a .c: say it may go unused */
	"",
	"stopped: the pad library's function is not linked into this module; nothing touched",
	"stopped: the pad export does not begin with a load from the table of contents",
	"stopped: the pad object is not near VSH's table of contents; nothing touched",
	"stopped: the XMB's pad reading is already off; nothing touched",
	"stopped: the manager pointer does not look right; nothing touched",
	"stopped: no pad on any port; nothing touched",
	"stopped: the ordinary read fails; nothing touched",
	"stopped: the XMB did not let go of the pad; given back untouched",
};

static u32 pad_rd32(u32 a) { return *(volatile u32 *)(u64)a; }
static u32 pad_rd8(u32 a) { return *(volatile unsigned char *)(u64)a; }
static void pad_wr8(u32 a, u32 v) { *(volatile unsigned char *)(u64)a = (unsigned char)v; }

/* port k's handle when a pad is there (its connected byte 1, a handle), else 0. The manager was checked by pad_find. */
static u32 pad_port_handle(const struct pad *p, u32 k)
{
	if (pad_rd8(PAD_CONNECTED(p->mgr, k)) != 1)
		return 0;
	return pad_rd32(PAD_RECORD(p->mgr, k));
}

/* the first port with a pad, or PAD_PORTS */
static u32 pad_first(const struct pad *p)
{
	u32 k;

	for (k = 0; k < PAD_PORTS; k++)
		if (pad_port_handle(p, k))
			return k;
	return PAD_PORTS;
}

/* Where the XMB keeps its pad state. Reads only. Returns PAD_OK or why not. */
static int pad_find(struct pad *p)
{
	u32 desc, code, toc, i0, k;

	p->obj = p->mgr = p->handle = p->state = p->good = p->lasterr = 0;
	p->seen = p->pressed = 0;
	p->last = PAD_PORTS;
	for (k = 0; k < PAD_PORTS; k++)
		p->port[k] = 0;
	desc = *(const volatile u32 *)&__slot_cellPadGetData;
	if (desc < PAD_VSH_LO || desc >= PAD_VSH_HI || (desc & 3))
		return PAD_NOT_LINKED;          /* still our own stub's address (or anything else that is not VSH's) */
	code = pad_rd32(desc);
	toc = pad_rd32(desc + 4);
	if (code < PAD_VSH_LO || code >= PAD_VSH_CODE_HI || (code & 3) || toc < PAD_VSH_LO || toc >= PAD_VSH_HI)
		return PAD_NOT_LINKED;
	i0 = pad_rd32(code);
	if ((i0 >> 26) != 32 || ((i0 >> 16) & 31) != 2)
		return PAD_NOT_A_LOAD;
	p->obj = pad_rd32(toc + (u32)(s32)(short)(i0 & 0xFFFF));
	if (p->obj < toc - PAD_NEAR || p->obj >= toc + PAD_NEAR)
		return PAD_OBJ_FAR;
	p->mgr = pad_rd32(p->obj + 4);
	if (pad_rd8(p->obj) != 1)
		return PAD_ALREADY_OFF;
	if (p->mgr < 0x10000u || (p->mgr & 3))
		return PAD_BAD_MANAGER;
	k = pad_first(p);
	if (k == PAD_PORTS)
		return PAD_NO_PAD;              /* no pad on any port */
	p->handle = pad_port_handle(p, k);
	return PAD_OK;
}

/* Make the XMB deaf. Returns PAD_OK, or why the pad was NOT taken (then nothing is left changed). */
static int pad_take(struct pad *p)
{
	u32 n, k;

	for (n = 0; n < PAD_WORDS; n++) p->data[n] = 0;
	for (k = 0; k < PAD_PORTS; k++)         /* the first port with a pad whose ordinary read works */
		if (pad_port_handle(p, k) && (u32)cellPadGetData(k, p->data) == 0)
			break;
	if (k == PAD_PORTS)
		return PAD_READ_FAILS;
	pad_wr8(p->obj, 0);
	lv2sc(SC_TIMER_USLEEP, PAD_SETTLE_USEC, 0, 0, 0, 0, 0);
	if ((u32)cellPadGetData(k, p->data) != PAD_IS_OFF) {
		pad_wr8(p->obj, 1);
		return PAD_NOT_LET_GO;
	}
	for (n = 0; n < PAD_WORDS; n++) p->data[n] = 0;
	for (n = 0; n < PAD_PORTS; n++) p->port[n] = 0;
	p->state = p->pressed = 0;
	p->last = PAD_PORTS;
	return PAD_OK;
}

/* One read of our own, every port: see the header. */
static void pad_read(struct pad *p)
{
	u32 k, h, r, s, seen = 0, all = 0;

	for (k = 0; k < PAD_PORTS; k++) {
		h = pad_port_handle(p, k);
		if (!h) {
			p->port[k] = 0;                 /* no pad there: it adds nothing */
			continue;
		}
		r = (u32)lv2sc(SC_HID_MANAGER_READ, h, 0xFF, (u64)(u32)(u64)p->data + 4, 0x80, 0, 0);
		if ((s32)r > 0) {
			p->good++;
			s = p->data[2];
			if (s & ~p->port[k]) {          /* a button newly down on THIS pad */
				p->pressed |= 1u << k;
				p->last = k;
			}
			p->port[k] = s;
		} else if (r != 0) {
			p->lasterr = r;
			p->port[k] = 0;                 /* an error: this port adds nothing, the others keep theirs */
			continue;
		}
		seen |= 1u << k;
		all |= p->port[k];
	}
	p->seen = seen;
	p->state = all;
}

/* the word at port k's record + 4 (see the header); only for a port below PAD_PORTS, the manager checked by pad_find */
static u32 pad_port_id(const struct pad *p, u32 k)
{
	return pad_rd32(PAD_RECORD(p->mgr, k) + 4);
}

/* Let the XMB hear the pad again. Returns 0 when the ordinary read of a port with a pad works afterwards, else the first
   such port's error; with no pad on any port, port 0's answer (as pad.h). */
static u32 pad_give(struct pad *p)
{
	u32 k, r, first = 0, any = 0;

	pad_wr8(p->obj, 1);
	lv2sc(SC_TIMER_USLEEP, PAD_SETTLE_USEC, 0, 0, 0, 0, 0);
	for (k = 0; k < PAD_PORTS; k++) {
		if (!pad_port_handle(p, k))
			continue;
		r = (u32)cellPadGetData(k, p->data);
		if (r == 0)
			return 0;
		if (!any)
			first = r;
		any = 1;
	}
	return any ? first : (u32)cellPadGetData(0, p->data);
}

#endif
/* ---- end of src/pad37.h ---- */
#include "calldesc.h"
#include "face_app.h"
#include "face_scale.h"
#include "face_pad.h"
#include "face_reset.h"
#include "face_bar.h"

extern u64 View_Find(const char *plugin_name);          /* paf F21655F3 */
extern u64 plugin_GetInterface(u32 view, u32 id);       /* paf 23AFB290 (mod13) */
extern u64 GetCurrentRunningMode(void);                 /* vshmain EB757101 */
extern u64 xsetting_CC56EB2D(void);                     /* xsetting CC56EB2D */
extern s32 vsh_E7C34044(s32 id);                        /* vsh E7C34044: a memory container by number */
extern u64 cellFsRmdir(const char *path);
extern u64 cellFsUnlink(const char *path);
extern u64 socket(s32 family, s32 type, s32 protocol);
extern u64 connect(s32 s, const void *addr, u32 len);
extern u64 send(s32 s, const void *buf, u64 len, s32 flags);
extern u64 shutdown(s32 s, s32 how);
extern u64 socketclose(s32 s);
extern u64 setsockopt(s32 s, s32 level, s32 name, const void *value, u32 len);
extern const u32 __slot_GetCurrentRunningMode;
extern const u32 __slot_xsetting_CC56EB2D;
extern const u32 __slot_vsh_E7C34044;

#define FB_PATH        "/dev_hdd0/tmp/prism_vshplug_fb.raw"
#define SLIST_PATH     "/dev_hdd0/tmp/wmtmp/slist.bin"
#define FONT_PATH      "/dev_hdd0/plugins/prism_xmb_font.bin"
#define BAR_PATH       "/dev_hdd0/plugins/prism_xmb_bar.bin"
#define BAR2_PATH      "/dev_hdd0/plugins/prism_xmb_bar2.bin"     /* mod33: PXB2, read first */
#define GAME_DIR       "/dev_hdd0/game/"
#define BAR_APP_TYPE   0x200                                    /* mod33: "launch type=" of a bar app sent to webMAN */
#define LIST_PATH      "/dev_hdd0/tmp/prism_games.txt"          /* lr/app games.h GAMES_LIST */
#define REQ_PATH       "/dev_hdd0/tmp/prism_start_req.txt"      /* lr/app main.c START_REQ */
#define PRISM_PLAY     "?PRSM00001"                             /* webMAN: start the app from the app_home icon */
#define FACE_TILES     4
#define BACKDROP_EVERY 1                                         /* mod35: the moving part every drawn frame (the app's path) */
#define APP_HOME       "/app_home"
#define APP_HOME_GAME  "/app_home/PS3_GAME"                     /* webMAN init/paths.h APP_HOME_DIR */
#define PRISM_DIR      "/dev_hdd0/game/PRSM00001"
#define SC_MAP_PATH    35                                       /* Cobra: map path1 to path2 (path2 0: unmap) */
#define BAR_FIRST      500000                                   /* the bar's item: the XMB's first frames (mod28) */
#define APP_FIRST      250000                                   /* the app's icon: shorter, the XMB is seen meanwhile */
#define EXEC_XMB_COMMAND 6              /* explore_plugin interface 1's command function (mod13) */
#define OPENED_WAIT    200              /* polls of 0.05 s (10 s) for the item's view to come */
#define MARKER_PATH    "/dev_hdd0/tmp/prism_xmb_try"
#define AWAY_PATH      "/dev_hdd0/tmp/prism_xmb_away"
#define USER_NUMBER_AT 0x30             /* the "which user is signed in" entry of the settings table */
#define SC_MEM_FREE        349
#define SC_MEM_FROM_CONT   350
#define PAGE_1M            0x400ULL
#define BORROW             (16u << 20)
#define APP_CONTAINER      1            /* vsh E7C34044's number for the "app" container (sLaunch) */
#define REQ_MAX            600

/* times: the timebase runs at 79.8 MHz */
#define TB_US(us)      ((u64)(us) * 798 / 10)
#define TB_HZ          79800000ull
#define COMBO          (PAD_L1 | PAD_R1)
#define COMBO_MAY      (COMBO | PAD_L2 | PAD_R2)
#define HOLD_TB        TB_US(300000)            /* L1 + R1 held 0.3 s */
#define IDLE_TB        TB_US(300000000)         /* 5 minutes without a press */
#define AWAY_TB        TB_US(1000000)           /* a face that opened by itself looks for the away file once a second */
#define MARKER_TB      TB_US(3000000)           /* the first face has been up 3 s */
#define START_MAX_TB   TB_US(60000000)          /* a start waits for the cancel keys 60 s at most */
#define SAY_TB         TB_US(250000)            /* ... and says so after 0.25 s */
#define FRAME_US       50000                    /* a frame at most every 0.05 s */
#define WATCH_USEC     50000
#define POLL_USEC      50000
#define GAME_USEC      1000000
#define XMB_WAIT_USEC  500000
#define XMB_WAIT_MAX   120
#define XMB_EXTRA      1000000
#define MARKER_USEC    60000000u
#define WATCH_HOLD     6                        /* L1 + R1 at the XMB: 0.3 s of 0.05 s looks */
#define WATCH_AWAY     20                       /* the watch loop looks at a left-over away file once a second */
#define NEAR_MAX       24
#define RELEASE_POLLS  20
#define CANCEL_KEYS    (PAD_UP | PAD_DOWN | PAD_LEFT | PAD_RIGHT | PAD_L2 | PAD_CIRCLE)	/* webMAN's abort_autoplay */

enum { AWAY_COMBO = 1, AWAY_TIME, AWAY_STOP, AWAY_LAUNCH, AWAY_NOPAD, AWAY_FILE, AWAY_QUIT, AWAY_XMB, AWAY_DISC };
enum { STAGE_XMB = 1, STAGE_BROWSER, STAGE_PAD, STAGE_TAKE, STAGE_SCREEN, STAGE_MEMORY, STAGE_APP, STAGE_RESET };
enum { XMB_PLAIN = 0, XMB_NO_TABLE, XMB_NO_USER, XMB_RUNNING, XMB_VIEW_UP, XMB_AWAY_FILE };

#define BUSY_VIEWS 8
static const char *const busy_view[BUSY_VIEWS] = {
	"videoplayer_plugin", "sysconf_plugin", "netconf_plugin", "software_update_plugin",
	"photoviewer_plugin", "audioplayer_plugin", "bdp_plugin", "download_plugin",
};

static struct screen scr;
static struct pad pad;
static char req[REQ_MAX];
static char chosen[REQ_MAX];
static char final_name[104];            /* mod30: the chosen game's name, as the last frame and the request say it */
static char xmb_cmd[5][96];             /* the commands for the chosen item, made before the block goes */
static u32 xmb_n, xmb_opened;           /* how many; 1 = an item was opened: watch for its view (BACK) */
static int xmb_kind;                    /* mod33: the opened item's kind (face_bar.h FACE_BAR_*) */
static char app_id[16];                 /* mod33: kind 2's folder name, copied out of the pack before the block goes */
static char app_dir[48];                /* mod33: /dev_hdd0/game/<app_id>, for the map */
static u32 xmb_seen, xmb_polls;         /* BACK: its view has come; polls since the item was opened */
static char say_buf[80];
static u32 block, opens, refused, marker_done, reset_ok, away_stale;

static void marker_remove(void);

static u64 __attribute__((noinline)) tb(void)
{
	register u64 v __asm__("3");
	__asm__ volatile(".long 0x7c6c42e6" : "=r"(v));	/* mftb r3 (the assembler's mftb is mfspr 268: mod24) */
	return v;
}

/* The away file is there and counts (AWAY in the header). One open and close: reads nothing. A left-over file
   (there at loading) counts only once it has been seen gone. */
static int away_file(void)
{
	s32 fd = -1;

	if ((u32)cellFsOpen(AWAY_PATH, 0, &fd, 0, 0) != 0) {
		away_stale = 0;
		return 0;
	}
	cellFsClose(fd);
	return !away_stale;
}

static u32 rd32(u32 a) { return *(volatile u32 *)(u64)a; }

/* ------------------------------------------------------------------ mod38: the launch cover (the header) */
#define SLOT_RENDER     0x00731bd8u     /* the custom render (vsh.elf 0x374ec4): custom_render_plugin's at the XMB */
#define MODE_AT         0x006fb080u     /* the clear mode: 7 = clear every frame, 0 = none, 8 = VSH's dim (0x3752e0) */
#define FADE_AT         0x00731c04u     /* the fade float: above 0.0 clears too */
#define CR_CODE_REF     0x00bc4578u     /* 13:26's render code: only for the log (ctext=) */
#define CR_DTOC         0x00008df8u     /* toc - the descriptor's address: both in custom_render's data segment (READ) */
#define CR_SIG_WORDS    8
static const u32 cr_sig[CR_SIG_WORDS] = {      /* custom_render_plugin.elf, text link 0x14578 (no relocation in them) */
	0xf821ff41u, 0x7c0802a6u, 0xfb610088u, 0xf80100d0u, 0x7c7b1b78u, 0xdbc100b0u, 0xdbe100b8u, 0xfb810090u,
};
#define PRX_LO          0x00010000u     /* where a descriptor and its code may be read */
#define PRX_HI          0x10000000u
#define COVER_BUFS_POLLS 50             /* the buffers: every 2 ms, 100 ms at most */
#define COVER_BUFS_USEC  2000
#define COVER_STEP_USEC  5000           /* while the cover is on, every wait in 5 ms steps */
#define COVER_LIMIT_TB   TB_US(20000000)        /* 20 s from the cover (the header) */
#define COVER_WATCH_N    100            /* after the drawing goes on: every 2 ms for 0.2 s */
#define COVER_WATCH_USEC 2000
#define COVER_FIXES      4
#define COVER_STOP_TB    TB_US(200000)  /* a frame that loaded our pointer before the restore has returned by then */
#define COVER_LINES      24
#define COVER_ROWS       16
#define COVER_PX         32
enum { COVER_LAUNCH = 1, COVER_DISC, COVER_APP };
enum { COV_GAME = 1, COV_FAILED, COV_LIMIT, COV_STOP, COV_RENDER, COV_MODE, COV_FACE };
enum { CVOFF_BUFS = 1, CVOFF_RENDER, CVOFF_DIM, CVOFF_FADE, CVOFF_SHOWN, CVOFF_SCALE, CVOFF_CAS };

volatile u32 cover_calls;               /* written by the no-op render on VSH's main thread */
static u32 cov_buf[2], cov_nbuf;
static struct {
	u32 on, v, mode0, mode_in, mode_touched, hk, lines, fixes, last_render, last_mode, last_fade, pitch, w, h;
	u32 buf[2], ref[2];
	u64 t0, t_on, t_off;
} cov;

/* mod39: the boot cover's state (the header); here so that the waits (cover_sleep) can look at it */
#define BOOT_EVENTS     40
static struct {
	u32 on, v, mode0, mode_in, mode_touched, hk, covers, given_up, why_not, sig, cr_seen, counting;
	u32 nbuf, buf[2], w, h, pitch, flips, last_fb, fixes, nev, lost;
	u64 t0, t_on, t_off;
	u32 ev[BOOT_EVENTS][4];
} boot;

/* The no-op custom render: void render(PhApplication *) as the draw calls it (0x374eec), r2 = our toc. Draws nothing. */
void __attribute__((used, noinline)) cover_render(u32 app)
{
	(void)app;
	cover_calls++;
}

/* compare-and-swap of one aligned word (lwarx / stwcx.): `new` is stored only if the word holds `old` at the store.
   Returns what the word held. */
static u32 cas32(u32 a, u32 old, u32 new)
{
	u32 seen;

	__asm__ volatile("1:\tlwarx %0,0,%1\n\tcmpw %0,%2\n\tbne- 2f\n\tstwcx. %3,0,%1\n\tbne- 1b\n2:"
			 : "=&r"(seen) : "b"((u64)a), "r"(old), "r"(new) : "cr0", "memory");
	return seen;
}

/* mod38p4's rule: is v custom_render_plugin's render descriptor? toc - v == 0x8df8, the code aligned and inside
   PRX_LO..PRX_HI (nothing outside is read), its first 8 words the render entry's. Fills code, toc, sig. */
static int cr_is(u32 v, u32 *code, u32 *toc, u32 *sig)
{
	u32 i;

	*code = *toc = *sig = 0;
	if (v == 0 || (v & 3) || v < PRX_LO || v >= PRX_HI - 8)
		return 0;
	*code = rd32(v);
	*toc = rd32(v + 4);
	if ((*code & 3) || *code < PRX_LO || *code >= PRX_HI - 4 * CR_SIG_WORDS)
		return 0;
	for (i = 0; i < CR_SIG_WORDS; i++)
		if (rd32(*code + 4 * i) == cr_sig[i])
			(*sig)++;
	return *toc - v == CR_DTOC && *sig == CR_SIG_WORDS;
}

static u32 cov_ms(void)
{
	return (u32)((tb() - cov.t0) * 1000 / TB_HZ);
}

/* BUFFERS: the values at 0x60201104 while the XMB still flips, every 2 ms until two were seen (100 ms at most) */
static void cover_bufs(void)
{
	static const char *const k[] = { " n=", " fb0=", " fb1=", " polls=" };
	u32 i, x, v[4];

	cov_nbuf = 0;
	cov_buf[0] = cov_buf[1] = 0;
	for (i = 0; i < COVER_BUFS_POLLS && cov_nbuf < 2; i++) {
		x = rd32(FB_OFFSET_AT);
		if (cov_nbuf == 0 || x != cov_buf[0])
			cov_buf[cov_nbuf++] = x;
		if (cov_nbuf < 2)
			plugin_sleep(COVER_BUFS_USEC);
	}
	v[0] = cov_nbuf; v[1] = cov_buf[0]; v[2] = cov_buf[1]; v[3] = i;
	log_kv(cursor, "cover bufs", 4, k, v);
}

/* 16 rows x 32 pixels of the buffer at b, FNV-1a (mod38p2's). Reads only. */
static u32 cover_sum(u32 b)
{
	u32 r, k, sum = 0x811c9dc5u;

	for (r = 0; r < COVER_ROWS; r++)
		for (k = 0; k < COVER_PX; k++)
			sum = (sum ^ rd32(b + (cov.h / 32 + r * (cov.h / 16)) * cov.pitch + (cov.w / 64 + k * (cov.w / 32)) * 4))
			      * 0x01000193u;
	return sum;
}

/* RESTORE: compare-and-swap only, ours -> v, then 0 -> the saved mode; what each found goes to the log. Never sleeps. */
static void cover_end(u32 why)
{
	static const char *const k[] = { " at=", " why=", " render=", " mode=", " held=" };
	u32 v[5];

	if (!cov.on)
		return;
	cov.on = 0;
	v[2] = cas32(SLOT_RENDER, cov.hk, cov.v);
	v[3] = !cov.mode_in ? 0xFFFFFFFFu : cov.mode_touched ? 0xFFFFFFFEu : cas32(MODE_AT, 0, cov.mode0);
	cov.t_off = tb();
	v[0] = cov_ms(); v[1] = why; v[4] = (u32)((cov.t_off - cov.t_on) * 1000 / TB_HZ);
	log_kv(cursor, "cover end", 5, k, v);
}

/* a change VSH made to one of the three words (what 1 render, 2 mode, 3 fade) */
static void cover_change(u32 what, u32 *last, u32 now)
{
	static const char *const k[] = { " at=", " what=", " old=", " new=" };
	u32 v[4];

	if (now == *last)
		return;
	if (cov.lines < COVER_LINES) {
		cov.lines++;
		v[0] = cov_ms(); v[1] = what; v[2] = *last; v[3] = now;
		log_kv(cursor, "cover chg", 4, k, v);
	}
	*last = now;
}

/* WHILE ON: the words, game mode, stop, the limit */
static void cover_poll(void)
{
	static const char *const k[] = { " at=", " mode=" };
	u32 r, m, f, g, v[2];

	if (!cov.on)
		return;
	r = rd32(SLOT_RENDER);
	m = rd32(MODE_AT);
	f = rd32(FADE_AT);
	cover_change(1, &cov.last_render, r);
	cover_change(2, &cov.last_mode, m);
	if (m != 0)
		cov.mode_touched = 1;            /* VSH's from now on: the restore leaves it */
	cover_change(3, &cov.last_fade, f);
	if (plugin_stop) {
		cover_end(COV_STOP);
		return;
	}
	g = (u32)GetCurrentRunningMode();
	if (g != 0) {
		v[0] = cov_ms(); v[1] = g;
		log_kv(cursor, "cover game", 2, k, v);
		cover_end(COV_GAME);
		return;
	}
	if (r != cov.hk) {
		cover_end(COV_RENDER);
		return;
	}
	if (m != 0 && m != 8) {
		cover_end(COV_MODE);
		return;
	}
	if (tb() - cov.t_on >= COVER_LIMIT_TB)
		cover_end(COV_LIMIT);
}

/* COVER, at the close (the drawing paused, the block here, the last frame in the buffer on the TV): kind 0 = none */
static void cover_try(u32 kind, u64 t0, const struct screen *s)
{
	static const char *const k_on[] = { " at=", " kind=", " render=", " mode=", " ctext=" };
	static const char *const k_off[] = { " at=", " kind=", " why=", " render=", " sig=" };
	u32 v[5], code = 0, toc = 0, sig = 0, fade, shown, a, m, why = 0;

	if (!kind)
		return;
	cov.t0 = t0;
	cov.v = rd32(SLOT_RENDER);
	cov.mode0 = rd32(MODE_AT);
	fade = rd32(FADE_AT);
	shown = s->start - LOCAL_MEMORY_BASE;
	if (cov_nbuf < 2)
		why = CVOFF_BUFS;
	else if (!cr_is(cov.v, &code, &toc, &sig))
		why = CVOFF_RENDER;
	else if (cov.mode0 == 8)
		why = CVOFF_DIM;
	else if ((s32)fade > 0)
		why = CVOFF_FADE;
	else if (shown != cov_buf[0] && shown != cov_buf[1])
		why = CVOFF_SHOWN;
	if (!why) {
		cov.pitch = s->pitch; cov.w = s->w; cov.h = s->h;
		cov.buf[0] = s->start;
		cov.buf[1] = LOCAL_MEMORY_BASE + (shown == cov_buf[0] ? cov_buf[1] : cov_buf[0]);
		if (face_app_rescale((unsigned *)(u64)cov.buf[1], s->pitch, s->w, s->h) != 0)
			why = CVOFF_SCALE;
	}
	if (!why) {
		cov.hk = PRX_ENTRY(cover_render);
		a = cas32(SLOT_RENDER, cov.v, cov.hk);
		cov.mode_in = cov.mode0 != 0;
		if (a != cov.v) {
			why = CVOFF_CAS;
		} else if (cov.mode_in && (m = cas32(MODE_AT, cov.mode0, 0)) != cov.mode0) {
			cas32(SLOT_RENDER, cov.hk, cov.v);      /* the render back: no cover with VSH's clear on */
			why = CVOFF_CAS;
		}
	}
	if (why) {
		v[0] = cov_ms(); v[1] = kind; v[2] = why; v[3] = cov.v; v[4] = sig;
		log_kv(cursor, "cover off", 5, k_off, v);
		return;
	}
	cov.on = 1;
	cov.t_on = tb();
	cov.lines = cov.fixes = cov.mode_touched = 0;
	cov.last_render = cov.hk;
	cov.last_mode = 0;
	cov.last_fade = fade;
	v[0] = cov_ms(); v[1] = kind; v[2] = cov.v; v[3] = cov.mode0; v[4] = code - CR_CODE_REF;
	log_kv(cursor, "cover on", 5, k_on, v);
	plugin_sleep(1000);                     /* (not in the run of stores) the two buffers as the cover leaves them */
	cov.ref[0] = cover_sum(cov.buf[0]);
	cov.ref[1] = cover_sum(cov.buf[1]);
}

/* HAND-OVER: the drawing has just gone on; 0.2 s of looks at both buffers; one that changed gets the canvas again */
static void cover_watch(void)
{
	static const char *const k[] = { " c0=", " c1=", " first0=", " first1=", " fixes=" };
	u32 i, b, v[5];

	v[0] = v[1] = v[2] = v[3] = 0;
	for (i = 1; i <= COVER_WATCH_N && cov.on; i++) {
		plugin_sleep(COVER_WATCH_USEC);
		for (b = 0; b < 2; b++) {
			if (cover_sum(cov.buf[b]) == cov.ref[b])
				continue;
			v[b]++;
			if (!v[2 + b])
				v[2 + b] = i;
			if (cov.fixes < COVER_FIXES
			    && face_app_rescale((unsigned *)(u64)cov.buf[b], cov.pitch, cov.w, cov.h) == 0)
				cov.fixes++;
		}
		cover_poll();
	}
	v[4] = cov.fixes;
	log_kv(cursor, "cover resume", 5, k, v);
}

/* WHILE ON: every wait in 5 ms steps, the words looked at after each (with no cover: one sleep, as before). mod39: the boot
   cover's words too (boot_poll, below) */
static void boot_poll(void);
static void cover_sleep(u32 usec)
{
	while ((cov.on || boot.on) && usec > COVER_STEP_USEC) {
		plugin_sleep(COVER_STEP_USEC);
		usec -= COVER_STEP_USEC;
		cover_poll();
		boot_poll();
	}
	plugin_sleep(usec);
	cover_poll();
	boot_poll();
}
#define plugin_sleep cover_sleep

static int combo_down(u32 s) { return (s & COMBO) == COMBO && !(s & ~COMBO_MAY); }


/* mod37: L1 + R1 held on ONE pad (a combination split over two pads is two people's buttons, not the combination) */
static int combo_pad(const struct pad *p)
{
	u32 k;

	for (k = 0; k < PAD_PORTS; k++)
		if (combo_down(p->port[k]))
			return 1;
	return 0;
}

/* mod37: the watcher's count for each port (mod36's for port 0, once per port) */
struct wport {
	u32 state, held, best, armed, episode, epstate;
};
static struct wport wp[PAD_PORTS];

/* after a face: each port's buttons as the face last read them (the newest), its count from 0 */
static void wp_from_face(void)
{
	u32 k;

	for (k = 0; k < PAD_PORTS; k++) {
		wp[k].state = pad.port[k];
		wp[k].held = wp[k].best = wp[k].episode = 0;
	}
}

/* Is d the address of a { code, toc } pair of the XMB program's own? Reads nothing outside that program. */
static int vsh_desc(u32 d)
{
	u32 code, toc;

	if (d < PAD_VSH_LO || d >= PAD_VSH_HI || (d & 3))
		return 0;
	code = rd32(d);
	toc = rd32(d + 4);
	return code >= PAD_VSH_LO && code < PAD_VSH_CODE_HI && !(code & 3) && toc >= PAD_VSH_LO && toc < PAD_VSH_HI;
}

/* The test webMAN's menu and sLaunch make before they open. XMB_PLAIN, or why not (and one value for the log). */
static u32 xmb_state(u32 *detail)
{
	u32 table, d, i;

	table = (u32)xsetting_CC56EB2D();
	*detail = table;
	if (table < PAD_VSH_LO || table >= PAD_VSH_HI || (table & 3))
		return XMB_NO_TABLE;
	d = rd32(table + USER_NUMBER_AT);
	*detail = d;
	if (!vsh_desc(d))
		return XMB_NO_TABLE;
	*detail = (u32)call_desc3(d, table, 0, 0);
	if ((s32)*detail < 0)
		return XMB_NO_USER;
	*detail = (u32)GetCurrentRunningMode();
	if (*detail != 0)
		return XMB_RUNNING;
	for (i = 0; i < BUSY_VIEWS; i++)
		if ((u32)View_Find(busy_view[i]) != 0) {
			*detail = i;
			return XMB_VIEW_UP;
		}
	return XMB_PLAIN;
}

/* ------------------------------------------------------------------ mod39: the boot cover (the header) */
#define USER_OBJ_AT     0x0073b120u     /* vsh.elf 0x48c784 (lis r31,0x74; lwz r0,-0x4ee0(r31)): the settings object, made on first use */
#define USER_NO_OBJ     0xFFFFFFFEu     /* "not asked": the object is not there yet */
#define USER_NO_TABLE   0xFFFFFFFDu
#define BOOT_POLL_USEC  10000           /* nobody signed in: the user number every 10 ms */
#define BOOT_STEP_USEC  2000            /* signed in, no cover: 0x731bd8 every 2 ms */
#define BOOT_WAIT_USEC  10000           /* the cover on: explore_plugin every 10 ms (the cover's own looks every 5 ms) */
#define BOOT_PAD_TB     TB_US(50000)    /* L1: an ordinary read of each port every 50 ms */
#define BOOT_SETTLE_TB  TB_US(500000)   /* explore_plugin came while we waited: 0.5 s before the face borrows (INFERRED guard) */
#define BOOT_EXPLORE_TB TB_US(60000000) /* explore_plugin never came: the face is tried after 60 s anyway (wait_for_xmb's 120 x 0.5 s) */
#define BOOT_LIMIT_TB   TB_US(15000000) /* the boot cover's time limit */
#define BOOT_FLIP_LOOKS 30              /* after the stores: two flips, every 2 ms, 60 ms at most */
#define BOOT_LOOKS      50              /* after the fill: 0.1 s of looks every 2 ms */
#define BOOT_COVERS     3               /* boot covers in one module's life at most */
#define PRISM_BG        0xff060a1au     /* lr/app ui.h VOID: Prism's backdrop, RGB 06 0A 1A */
enum { BT_START = 1, BT_USER, BT_CR, BT_ON, BT_EXPLORE, BT_FACE, BT_BORROW, BT_APP, BT_BAR, BT_DISC, BT_PAD, BT_PAUSE, BT_FIRST,
       BT_END, BT_OUT, BT_GAMEEND, BT_AGAIN, BT_L1, BT_LEND };
enum { BOOT_HAND = 1, BOOT_REFUSED, BOOT_LIMIT, BOOT_STOP, BOOT_RENDER, BOOT_MODE, BOOT_GAME, BOOT_OUT, BOOT_SKIP };
enum { BOFF_BUFS = 1, BOFF_RENDER, BOFF_DIM, BOFF_FADE, BOFF_SHOWN, BOFF_SIZE, BOFF_CAS, BOFF_GAME, BOFF_L1 };

static u32 boot_ms(void)
{
	return (u32)((tb() - boot.t0) * 1000 / TB_HZ);
}

/* TIMELINE: one event, kept for the next flush (at= from module start, sys= since power-on) */
static void boot_ev(u32 what, u32 v)
{
	u64 now = tb();

	if (boot.nev >= BOOT_EVENTS) {
		boot.lost++;
		return;
	}
	boot.ev[boot.nev][0] = (u32)((now - boot.t0) * 1000 / TB_HZ);
	boot.ev[boot.nev][1] = (u32)(now * 1000 / TB_HZ);
	boot.ev[boot.nev][2] = what;
	boot.ev[boot.nev][3] = v;
	boot.nev++;
}

static void boot_flush(void)
{
	static const char *const k[] = { " at=", " sys=", " what=", " v=" };
	u32 i, v[4];

	for (i = 0; i < boot.nev; i++)
		log_kv(cursor, "t", 4, k, boot.ev[i]);
	if (boot.lost) {
		v[0] = boot_ms(); v[1] = (u32)(tb() * 1000 / TB_HZ); v[2] = 0; v[3] = boot.lost;
		log_kv(cursor, "t", 4, k, v);
	}
	boot.nev = boot.lost = 0;
}

/* SIGN-IN: the user number, asked only once VSH's settings object exists (the header) */
static u32 user_now(void)
{
	u32 table, d;

	if (!rd32(USER_OBJ_AT))
		return USER_NO_OBJ;
	table = (u32)xsetting_CC56EB2D();
	if (table < PAD_VSH_LO || table >= PAD_VSH_HI || (table & 3))
		return USER_NO_TABLE;
	d = rd32(table + USER_NUMBER_AT);
	if (!vsh_desc(d))
		return USER_NO_TABLE;
	return (u32)call_desc3(d, table, 0, 0);
}

/* the buffer on the TV now; a change while counting is a flip */
static u32 boot_fb(void)
{
	u32 x = rd32(FB_OFFSET_AT);

	if (boot.counting && x != boot.last_fb)
		boot.flips++;
	boot.last_fb = x;
	return x;
}

/* BUFFERS (the header) */
static void boot_bufs(void)
{
	static const char *const k[] = { " n=", " fb0=", " fb1=", " polls=" };
	u32 i, x, v[4];

	boot.nbuf = 0;
	boot.buf[0] = boot.buf[1] = 0;
	for (i = 0; i < COVER_BUFS_POLLS && boot.nbuf < 2 && !plugin_stop; i++) {
		x = boot_fb();
		if (boot.nbuf == 0 || x != boot.buf[0])
			boot.buf[boot.nbuf++] = x;
		if (boot.nbuf < 2)
			plugin_sleep(COVER_BUFS_USEC);
	}
	v[0] = boot.nbuf; v[1] = boot.buf[0]; v[2] = boot.buf[1]; v[3] = i;
	log_kv(cursor, "boot bufs", 4, k, v);
}

/* Prism's flat colour into the visible part of one display buffer (64-bit stores, two pixels each) */
static void boot_fill(u32 b)
{
	u32 y, x, n = boot.w / 2;
	u64 two = (u64)PRISM_BG << 32 | PRISM_BG;

	for (y = 0; y < boot.h; y++) {
		volatile u64 *p = (volatile u64 *)(u64)(b + y * boot.pitch);
		for (x = 0; x < n; x++)
			p[x] = two;
	}
}

/* 16 rows x 32 pixels of a display buffer, FNV-1a (mod38p2's). Reads only. */
static u32 boot_sum(u32 b)
{
	u32 r, k, sum = 0x811c9dc5u;

	for (r = 0; r < COVER_ROWS; r++)
		for (k = 0; k < COVER_PX; k++)
			sum = (sum ^ rd32(b + (boot.h / 32 + r * (boot.h / 16)) * boot.pitch + (boot.w / 64 + k * (boot.w / 32)) * 4))
			      * 0x01000193u;
	return sum;
}

/* RESTORE (the header): compare-and-swap only, the render first; never sleeps */
static void boot_end(u32 why)
{
	static const char *const k[] = { " at=", " why=", " render=", " mode=", " held=" };
	u32 v[5];

	if (!boot.on)
		return;
	boot.on = 0;
	if (why == BOOT_LIMIT || why == BOOT_MODE)
		boot.given_up = 1;              /* the limit, or VSH's own clear mode: not covered again this time */
	v[2] = cas32(SLOT_RENDER, boot.hk, boot.v);
	v[3] = !boot.mode_in ? 0xFFFFFFFFu : boot.mode_touched ? 0xFFFFFFFEu : cas32(MODE_AT, 0, boot.mode0);
	boot.t_off = tb();
	v[0] = boot_ms(); v[1] = why; v[4] = (u32)((boot.t_off - boot.t_on) * 1000 / TB_HZ);
	boot_ev(BT_END, why);
	log_kv(cursor, "boot end", 5, k, v);
}

/* WHILE ON (from every wait, cover_sleep) */
static void boot_poll(void)
{
	u32 r, m;

	if (!boot.on)
		return;
	r = rd32(SLOT_RENDER);
	m = rd32(MODE_AT);
	if (m != 0)
		boot.mode_touched = 1;          /* VSH's from now on: the restore leaves it */
	if (plugin_stop) {
		boot_end(BOOT_STOP);
		return;
	}
	if ((u32)GetCurrentRunningMode() != 0) {
		boot_end(BOOT_GAME);
		return;
	}
	if (r != boot.hk) {
		boot_end(BOOT_RENDER);
		return;
	}
	if (m != 0 && m != 8) {
		boot_end(BOOT_MODE);
		return;
	}
	if ((s32)user_now() <= 0) {
		boot_end(BOOT_OUT);
		return;
	}
	if (tb() - boot.t_on >= BOOT_LIMIT_TB)
		boot_end(BOOT_LIMIT);
}

/* after the fill: 0.1 s of looks; a buffer that changed is filled again */
static void boot_look(void)
{
	static const char *const k[] = { " c0=", " c1=", " first0=", " first1=", " fixes=" };
	u32 i, b, ref[2], v[5];

	ref[0] = boot_sum(LOCAL_MEMORY_BASE + boot.buf[0]);
	ref[1] = boot_sum(LOCAL_MEMORY_BASE + boot.buf[1]);
	v[0] = v[1] = v[2] = v[3] = 0;
	boot.fixes = 0;
	for (i = 1; i <= BOOT_LOOKS && boot.on; i++) {
		plugin_sleep(COVER_WATCH_USEC);
		for (b = 0; b < 2 && boot.on; b++) {
			if (boot_sum(LOCAL_MEMORY_BASE + boot.buf[b]) == ref[b])
				continue;
			v[b]++;
			if (!v[2 + b])
				v[2 + b] = i;
			if (boot.fixes < COVER_FIXES) {
				boot_fill(LOCAL_MEMORY_BASE + boot.buf[b]);
				boot.fixes++;
			}
		}
	}
	v[4] = boot.fixes;
	log_kv(cursor, "boot look", 5, k, v);
}

/* COVER (the header): one try; anything not yet right is tried again 2 ms later, anything that cannot become right gives up */
static void boot_try(void)
{
	static const char *const k[] = { " at=", " render=", " mode=", " flips=", " ctext=" };
	u32 v, code = 0, toc = 0, sig = 0, mode0, fade, shown, unk = 0, i, n, last, x, vv[5];

	v = rd32(SLOT_RENDER);
	if (!cr_is(v, &code, &toc, &sig)) {
		boot.why_not = BOFF_RENDER;
		boot.v = v;
		boot.sig = sig;
		return;
	}
	if (!boot.cr_seen) {
		boot.cr_seen = 1;
		boot_ev(BT_CR, v);
	}
	boot.v = v;                             /* (for the "boot off" line if no cover ever goes in) */
	boot.sig = sig;
	mode0 = rd32(MODE_AT);
	fade = rd32(FADE_AT);
	if (mode0 == 8 || (s32)fade > 0) {
		boot.why_not = mode0 == 8 ? BOFF_DIM : BOFF_FADE;
		return;
	}
	if (boot.nbuf < 2)
		boot_bufs();
	boot.w = (u32)getDisplayWidth();
	boot.h = (u32)getDisplayHeight();
	boot.pitch = 0;
	getDisplayPitch(&boot.pitch, &unk);
	shown = boot_fb();
	if (boot.nbuf < 2)
		boot.why_not = BOFF_BUFS;
	else if (shown != boot.buf[0] && shown != boot.buf[1])
		boot.why_not = BOFF_SHOWN;
	else if (boot.w < 480 || boot.w > SCREEN_MAX_W || boot.h < 480 || boot.h > SCREEN_MAX_H || (boot.w & 1)
		 || boot.pitch < boot.w * 4 || boot.pitch > 4 * 4096 || (boot.pitch & 7))
		boot.why_not = BOFF_SIZE;
	else
		boot.why_not = 0;
	if (boot.why_not) {
		boot.given_up = 1;
		return;
	}
	boot.hk = PRX_ENTRY(cover_render);
	if (cas32(SLOT_RENDER, v, boot.hk) != v) {
		boot.why_not = BOFF_CAS;
		return;
	}
	boot.mode_in = mode0 != 0;
	if (boot.mode_in && cas32(MODE_AT, mode0, 0) != mode0) {
		cas32(SLOT_RENDER, boot.hk, v);         /* the render back: no cover with VSH's clear on */
		boot.why_not = BOFF_CAS;
		return;
	}
	boot.on = 1;
	boot.v = v;
	boot.mode0 = mode0;
	boot.mode_touched = 0;
	boot.t_on = tb();
	boot.covers++;
	boot.counting = 0;
	boot_ev(BT_ON, boot.flips);
	/* two flips (or 60 ms): a frame VSH had begun with custom_render's render is out of the way */
	last = rd32(FB_OFFSET_AT);
	for (i = n = 0; i < BOOT_FLIP_LOOKS && n < 2 && boot.on; i++) {
		plugin_sleep(COVER_BUFS_USEC);
		x = rd32(FB_OFFSET_AT);
		if (x != last) {
			n++;
			last = x;
		}
	}
	if (!boot.on)
		return;
	boot_fill(LOCAL_MEMORY_BASE + boot.buf[0]);
	boot_fill(LOCAL_MEMORY_BASE + boot.buf[1]);
	vv[0] = boot_ms(); vv[1] = v; vv[2] = mode0; vv[3] = boot.flips; vv[4] = code - CR_CODE_REF;
	log_kv(cursor, "boot on", 5, k, vv);
	boot_look();
}

/* L1 down on any pad that answers with data (an ordinary read, as webMAN's "if L1") */
static u32 boot_l1(void)
{
	u32 k, data[PAD_WORDS];

	for (k = 0; k < PAD_PORTS; k++)
		if ((u32)cellPadGetData(k, data) == 0 && (s32)data[0] > 0 && (data[2] & PAD_L1))
			return 1;
	return 0;
}

static u32 refuse(u32 stage, u32 why, u32 detail)
{
	static const char *const k[] = { " stage=", " why=", " detail=" };
	u32 v[3];

	refused++;
	v[0] = stage; v[1] = why; v[2] = detail;
	log_kv(cursor, "not opened", 3, k, v);
	boot_end(BOOT_REFUSED);                 /* mod39: a face that does not open gives the boot cover back */
	return stage;
}

/* The app's things back to load time, then the block back to the XMB. */
static void give_back(void)
{
	static const char *const k[] = { " ret=" };
	u32 v;

	face_app_close();
	v = (u32)lv2sc(SC_MEM_FREE, block, 0, 0, 0, 0, 0);
	block = 0;
	log_kv(cursor, "free", 1, k, &v);
}

/* "Let go of L2 to start." for the cancel keys down in s */
static void say_held(u32 s)
{
	static const char *const name[3] = { "L2", "Circle", "the arrows" };
	const u32 bit[3] = { PAD_L2, PAD_CIRCLE, PAD_UP | PAD_DOWN | PAD_LEFT | PAD_RIGHT };
	u32 n = 0, i, k, first = 1;

	for (i = 0; "Let go of "[i]; i++)
		say_buf[n++] = "Let go of "[i];
	for (k = 0; k < 3; k++) {
		if (!(s & bit[k]))
			continue;
		if (!first)
			for (i = 0; " and "[i]; i++)
				say_buf[n++] = " and "[i];
		for (i = 0; name[k][i]; i++)
			say_buf[n++] = name[k][i];
		first = 0;
	}
	for (i = 0; " to start the game."[i]; i++)
		say_buf[n++] = " to start the game."[i];
	say_buf[n] = 0;
	face_app_say(say_buf);
}

/* the module's time base, as face_app.h's clock */
static unsigned long long face_clock(void)
{
	return tb();
}

/* LISTS: the request the app reads at its start (lr/app main.c start_req_read): "PRISMREQ1\n<plat>\n<path>\n".
   The bytes written, or 0. Written whole each time (O_TRUNC); the app deletes it once read. */
static u32 app_request(const char *path, u32 plat, const char *name)
{
	static const char *const k[] = { " ret=", " bytes=" };
	static char b[REQ_MAX];
	u32 n = 0, i, v[2];
	u64 wrote = 0;
	s32 fd = -1;

	for (i = 0; "PRISMREQ1\n"[i]; i++)
		b[n++] = "PRISMREQ1\n"[i];
	b[n++] = (char)('0' + (plat & 3));
	b[n++] = '\n';
	for (i = 0; path[i] && n < REQ_MAX - 2; i++)
		b[n++] = path[i];
	b[n++] = '\n';
	for (i = 0; name[i] && i < 100 && n < REQ_MAX - 2; i++)	/* mod30: the name the face showed (the app: under 104) */
		if (name[i] != '\n' && name[i] != '\r')
			b[n++] = name[i];
	if (name[0])
		b[n++] = '\n';
	v[0] = (u32)cellFsOpen(REQ_PATH, O_WRONLY | O_CREAT | O_TRUNC, &fd, 0, 0);
	if (v[0] == 0) {
		cellFsWrite(fd, b, n, &wrote);
		cellFsClose(fd);
	}
	v[1] = (u32)wrote;
	log_kv(cursor, "req", 2, k, v);
	return v[1] == n ? n : 0;
}

/* webMAN plays the path (as "/dev_hdd0/..."): mod23's request. The bytes sent, or 0. */
static u32 launch(const char *path, u32 type)
{
	static const char *const k[] = { " type=", " sock=", " conn=", " sent=" };
	static const unsigned char to_webman[16] = { 16, 2, 0, 80, 127, 0, 0, 1 };      /* len, AF_INET, port 80, 127.0.0.1 */
	static const u64 wait_send[2] = { 5, 0 };                                       /* 5 s, as a timeval */
	u32 v[4], n = 0, i;
	s32 sock;

	v[0] = type; v[1] = 0xFFFFFFFFu; v[2] = 0xFFFFFFFFu; v[3] = 0;
	for (i = 0; "GET /play.ps3"[i]; i++)
		req[n++] = "GET /play.ps3"[i];
	for (i = 0; path[i] && n < REQ_MAX - 6; i++) {
		if (path[i] == ' ') {
			req[n++] = '%'; req[n++] = '2'; req[n++] = '0';
		} else {
			req[n++] = path[i];
		}
	}
	req[n++] = '\r';
	req[n++] = '\n';
	req[n] = 0;
	sock = (s32)socket(2, 1, 0);                    /* AF_INET, SOCK_STREAM */
	v[1] = (u32)sock;
	if (sock >= 0) {
		setsockopt(sock, 0xFFFF, 0x1005, wait_send, sizeof(wait_send));      /* SOL_SOCKET, SO_SNDTIMEO */
		v[2] = (u32)connect(sock, to_webman, sizeof(to_webman));
		if (v[2] == 0 && (s32)send(sock, req, n, 0) == (s32)n)
			v[3] = n;
		shutdown(sock, 2);
		socketclose(sock);
	}
	log_kv(cursor, "launch", 4, k, v);
	return v[3];
}

/* The face, from taking the pad to giving everything back (and starting a game if the app chose one).
   by_itself: the face opens without being asked (at loading, after a game): then it opens with no pad on port 0 too,
   and takes the pad when it comes (mod22). 0, or the stage that refused. */
/* text a + b into out (n bytes), cut to fit */
static void join(char *out, u32 n, const char *a, const char *b)
{
	u32 k = 0;

	while (*a && k + 1 < n)
		out[k++] = *a++;
	while (*b && k + 1 < n)
		out[k++] = *b++;
	out[k] = 0;
}

/* OPEN: the commands for what the bar chose, made while the bar's pack (in the block) is still there */
static void xmb_commands(void)
{
	const char *cat, *seg, *key, *arg;

	face_bar_chosen2(&xmb_kind, &cat, &seg, &key, &arg);
	xmb_n = 0;
	app_id[0] = 0;
	if (*seg && xmb_kind == FACE_BAR_APP) {     /* mod33: kind 2: only its folder name, now (the pack goes with the block) */
		join(app_id, sizeof app_id, arg, "");
		return;
	}
	join(xmb_cmd[xmb_n++], sizeof xmb_cmd[0], "close_all_list", "");
	join(xmb_cmd[xmb_n++], sizeof xmb_cmd[0], "focus_category ", cat);
	if (*seg) {
		join(xmb_cmd[xmb_n++], sizeof xmb_cmd[0], "focus_segment_index ", seg);
		if (xmb_kind == FACE_BAR_FIXED)         /* mod33: a folder (kind 1) is opened as webMAN opens it: no focus_index */
			join(xmb_cmd[xmb_n++], sizeof xmb_cmd[0], "focus_index ", key);
		join(xmb_cmd[xmb_n++], sizeof xmb_cmd[0], "exec_push", "");
	}
}

/* OPEN, with the XMB drawing and hearing: its item browser's command function, as mod13; webMAN's pauses (ms) after
   each command; first: the wait for the XMB's first frames after the face; watch: an item's view is watched (BACK) */
static const u32 bar_pause[5] = { 150, 100, 100, 200, 0 };
static const u32 folder_pause[4] = { 150, 100, 300, 0 };      /* mod33: kind 1, webMAN's exec_xmb_item with no focus_index */

static int (*xmb_push_guard)(void);
static u32 xmb_pushed;                  /* mod38: the last command (exec_push) went out: the start was issued */

static void xmb_open(const u32 *pause_ms, u32 first, u32 watch)
{
	static const char *const k_xmb[] = { " item=", " ret=" };
	u32 view, iface, desc = 0, k, v[2];

	xmb_pushed = 0;
	plugin_sleep(first);
	view = (u32)View_Find("explore_plugin");
	iface = view ? (u32)plugin_GetInterface(view, 1) : 0;
	if (iface)
		desc = rd32(iface + 4 * EXEC_XMB_COMMAND);
	if (view == 0 || iface == 0 || desc < 0x10000u || (desc & 3) || rd32(desc) < 0x10000u || (rd32(desc) & 3) || rd32(desc + 4) == 0) {
		v[0] = 0; v[1] = 0xFFFFFFFFu;
		log_kv(cursor, "xmb", 2, k_xmb, v);
		return;
	}
	for (k = 0; k < xmb_n && !plugin_stop; k++) {
		if (xmb_push_guard && k + 1 == xmb_n && !xmb_push_guard()) {    /* mod36: the disc is not (still) there: no press */
			xmb_n = k;
			break;
		}
		v[0] = k + 1;
		v[1] = (u32)call_desc3(desc, (u64)(u32)(u64)xmb_cmd[k], 0, 0);
		if (k + 1 == xmb_n)
			xmb_pushed = 1;
		log_kv(cursor, "xmb", 2, k_xmb, v);
		plugin_sleep(pause_ms[k] * 1000);
	}
	xmb_opened = watch && xmb_n > 2;        /* an item, not a column (mod30: the app's icon is never watched) */
	xmb_seen = 0;                           /* a new watch (11-28: the counts of an earlier one were kept) */
	xmb_polls = 0;
}

/* mod30: /app_home/PS3_GAME -> Prism's folder, as webMAN's set_app_home for a game folder (unmap_app_home first: the
   two unmaps; their answers are only logged, nothing may have been mapped). 1 = mapped */
static u32 app_home_map(const char *dir)        /* mod33: any app's folder (mod30: PRISM_DIR only) */
{
	static const char *const k[] = { " un1=", " un2=", " map=" };
	u32 v[3];

	v[0] = (u32)lv2sc(SC_MAP_PATH, (u64)(u32)(u64)APP_HOME, 0, 0, 0, 0, 0);
	v[1] = (u32)lv2sc(SC_MAP_PATH, (u64)(u32)(u64)APP_HOME_GAME, 0, 0, 0, 0, 0);
	v[2] = (u32)lv2sc(SC_MAP_PATH, (u64)(u32)(u64)APP_HOME_GAME, (u64)(u32)(u64)dir, 0, 0, 0, 0);
	log_kv(cursor, "map", 3, k, v);
	return v[2] == 0;
}

/* mod30: the XMB presses its app icon (now Prism): webMAN's exec_xmb_item for APP_GAME, its commands and waits
   (50 before, 150, 100, 100 + 200 before exec_push; the 50 is in APP_FIRST) */
static void app_xmb_start(void)
{
	static const u32 app_pause[4] = { 150, 100, 300, 0 };

	xmb_n = 0;
	join(xmb_cmd[xmb_n++], sizeof xmb_cmd[0], "close_all_list", "");
	join(xmb_cmd[xmb_n++], sizeof xmb_cmd[0], "focus_category ", "game");
	join(xmb_cmd[xmb_n++], sizeof xmb_cmd[0], "focus_segment_index ", "seg_gamedebug");
	join(xmb_cmd[xmb_n++], sizeof xmb_cmd[0], "exec_push", "");
	xmb_open(app_pause, APP_FIRST, 0);
}

/* mod33: kind 2, with the XMB drawing and hearing: the app in /dev_hdd0/game/<app_id> through the XMB's app icon, as
   mod30 starts Prism; a request left over first deleted (the app would start ITS game: lr/app main.c start_req_read
   honours one younger than 90 s); the map refused: webMAN's /play.ps3?<app_id> */
static u32 bar_app_open(void)
{
	static const char *const k[] = { " ret=" };
	char q[20];
	u32 v;

	v = (u32)cellFsUnlink(REQ_PATH);
	log_kv(cursor, "unreq", 1, k, &v);
	join(app_dir, sizeof app_dir, GAME_DIR, app_id);
	if (app_home_map(app_dir)) {
		app_xmb_start();
		return xmb_pushed;
	}
	join(q, sizeof q, "?", app_id);
	return launch(q, BAR_APP_TYPE) != 0;
}


/* ------------------------------------------------------------------ mod36: the disc in the drive (the header) */
#define SC_COBRA          8               /* Cobra's own system call (webMAN-MOD cobra/syscall8.h SC_COBRA_SYSCALL8) */
#define COBRA_DISC_TYPE   0x7020          /* SYSCALL8_OPCODE_GET_DISC_TYPE: real, effective, fake device types */
#define COBRA_EMU_STATE   0x7023          /* SYSCALL8_OPCODE_GET_EMU_STATE: { size, disc_emulation, first file } */
#define EMU_PATH_MAX      0x420           /* Cobra 8.5 lv2/io.h MAX_PATH: sys_emu_state_t is 8 + this bytes */
#define DT_PS3_BD         0xFF71          /* Cobra's device types (webMAN-MOD cobra/storage.h DEVICE_TYPE_*) */
#define DT_PS3_DVD        0xFF70
#define DT_PS2_DVD        0xFF61
#define DT_PS2_CD         0xFF60
#define DT_PSX_CD         0xFF50
#define DT_BDROM          0x40            /* .. 0x43 BD-RE: every BD */
#define DT_BDMRE          0x43
#define DT_DVD            0x10
#define DT_CD             0x08
#define DISC_LOOK_TB      TB_US(1000000)  /* the face looks at the drive once a second */
#define DISC_READS        15              /* looks that may try a disc's files for its name */
#define DISC_SETTLE_TB    TB_US(4000000)  /* pressed only once seen in the drive 4 s (the XMB lists it some time after) */
#define DISC_SETTLE_USEC  100000
#define UNMOUNT_POLLS     40              /* after webMAN's unmount: Cobra asked every 0.25 s, 10 s at most */
#define UNMOUNT_USEC      250000
#define SFO_POLLS         20              /* a PS3 disc: its PARAM.SFO must open within 10 s */
#define SFO_USEC          500000
#define SFO_PATH          "/dev_bdvd/PS3_GAME/PARAM.SFO"
#define CNF_PATH          "/dev_bdvd/SYSTEM.CNF"
enum { DISC_AT_UNMOUNT = 2, DISC_AT_LOOK, DISC_AT_PUSH };

extern u64 cellFsRead(s32 fd, void *buf, u64 nbytes, u64 *nread);

struct disc {
	u32 ret, real, eff, emu;        /* Cobra's answers (emu: disc_emulation; ~0 not known) */
	u32 kind, film, reads;          /* the tile's kind (FACE_DISC_*, 0 none); a film's kind once its file was found; reads left */
	char id[12], title[64];         /* "" = not read */
	u64 since;                      /* when this disc (its real type) was first seen in the drive */
};
static struct disc dnow = { 0xFFFFFFFFu, 0, 0, 0, 0, 0, 0, "", "", 0 };
static u32 face_again;                  /* a disc start that did not happen: Prism in front again (plugin_main) */
static const char *open_note;           /* said on the app's note line when the next face opens */
static u8 disc_buf[4096];
static const char *const disc_seg[7] = { "", "seg_device", "seg_device", "seg_device", "seg_bdmav_device", "seg_dvdv_device",
                                         "seg_avchd_device" };

/* Cobra's view of the drive; its error (then no disc is known) */
static u32 cobra_disc(u32 *real, u32 *eff, u32 *emu)
{
	static u32 rdt, edt, fdt;
	static struct { s32 size, emu; char first[EMU_PATH_MAX]; } st;
	u32 ret;

	*real = *eff = 0;
	*emu = 0xFFFFFFFFu;
	rdt = edt = fdt = 0;
	ret = (u32)lv2sc(SC_COBRA, COBRA_DISC_TYPE, (u64)(u32)(u64)&rdt, (u64)(u32)(u64)&edt, (u64)(u32)(u64)&fdt, 0, 0);
	if (ret != 0)
		return ret;                     /* no answer: no disc known (a failed call never makes a tile) */
	st.size = (s32)sizeof st;
	st.emu = -1;
	ret = (u32)lv2sc(SC_COBRA, COBRA_EMU_STATE, (u64)(u32)(u64)&st, 0, 0, 0, 0);
	if (ret != 0)
		return ret;                     /* whether an image hides the disc is not known: no disc known either */
	*real = rdt;
	*eff = edt;
	*emu = (u32)st.emu;
	return 0;
}

/* a device type Cobra 8.5 gives (webMAN-MOD cobra/storage.h DEVICE_TYPE_*: a CD, a DVD, the BDs, the PS discs); any other
   value is not one it gives: nothing is known (2026-12-01, the coordinator: an unknown type can never make a tile) */
static int disc_known(u32 t)
{
	return t == DT_CD || t == DT_DVD || (t >= DT_BDROM && t <= DT_BDMRE) || t == DT_PSX_CD || t == DT_PS2_CD
	       || t == DT_PS2_DVD || t == DT_PS3_DVD || t == DT_PS3_BD;
}

/* what kind of disc the XMB would show for these answers, before its files are read; *hidden = an image is mounted:
   the XMB's disc item is then not this disc. Emulation off: Cobra's EFFECTIVE type is what the XMB sees (a burned PS
   disc as a PS disc); on: only the real type says what the disc is. No disc (real 0), a type Cobra never gives, or an
   emulation state it never gives (EMU_OFF 0 .. EMU_DVD 6; ~0: not known): no tile. */
static u32 disc_base(u32 real, u32 eff, u32 emu, u32 *hidden)
{
	u32 t;

	*hidden = emu != 0;
	if (!real)
		return FACE_DISC_NONE;
	if (emu > 6 || !disc_known(real) || (!*hidden && !disc_known(eff)))
		return FACE_DISC_NONE;
	t = *hidden ? real : eff;
	if (t == DT_PS3_BD || t == DT_PS3_DVD)
		return FACE_DISC_PS3;
	if (t == DT_PS2_DVD || t == DT_PS2_CD)
		return FACE_DISC_PS2;
	if (t == DT_PSX_CD)
		return FACE_DISC_PS1;
	if (t >= DT_BDROM && t <= DT_BDMRE)
		return FACE_DISC_BD;
	if (t == DT_DVD)
		return FACE_DISC_DVD;
	return FACE_DISC_NONE;                  /* a CD that is not a PS disc (music, data): neither a game nor a film */
}

/* a file of the disc's into disc_buf (n bytes at most): the bytes read, or -1 (it does not open) */
static s32 disc_read(const char *path, u32 n)
{
	s32 fd = -1;
	u64 got = 0;

	if ((u32)cellFsOpen(path, 0, &fd, 0, 0) != 0)
		return -1;
	cellFsRead(fd, disc_buf, n, &got);
	cellFsClose(fd);
	return got > n ? (s32)n : (s32)got;
}

static u32 le16(const u8 *p) { return (u32)p[0] | (u32)p[1] << 8; }
static u32 le32(const u8 *p) { return (u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24; }

/* one key of a PARAM.SFO image (n bytes): "\0PSF", key table at +8, data table at +12, entries at +16, each 16 bytes from
   +20 (key offset le16, format le16, length le32, room le32, data offset le32). 1 = found (out cut to outn - 1) */
static int sfo_key(const u8 *d, u32 n, const char *key, char *out, u32 outn)
{
	u32 kt, dt, cnt, i, ko, len, dof, k;

	out[0] = 0;
	if (n < 20 || d[0] != 0 || d[1] != 'P' || d[2] != 'S' || d[3] != 'F')
		return 0;
	kt = le32(d + 8);
	dt = le32(d + 12);
	cnt = le32(d + 16);
	if (kt > n || dt > n || cnt > (n - 20) / 16)
		return 0;
	for (i = 0; i < cnt; i++) {
		const u8 *e = d + 20 + 16 * i;

		ko = kt + le16(e);
		len = le32(e + 4);
		dof = le32(e + 12);
		if (ko >= n || dof > n - dt || len > n - dt - dof)
			continue;
		dof += dt;
		for (k = 0; key[k] && ko + k < n && d[ko + k] == (u8)key[k]; k++)
			;
		if (key[k] || ko + k >= n || d[ko + k] != 0)
			continue;
		for (k = 0; k < len && k + 1 < outn && d[dof + k]; k++)
			out[k] = (char)d[dof + k];
		out[k] = 0;
		return 1;
	}
	return 0;
}

/* t[0..n) holds s at its first place: that place, or n */
static u32 disc_find(const char *t, u32 n, const char *s)
{
	u32 i, k;

	for (i = 0; i < n; i++) {
		for (k = 0; s[k] && i + k < n && t[i + k] == s[k]; k++)
			;
		if (!s[k])
			return i;
	}
	return n;
}

/* SYSTEM.CNF's boot file, as lr/app manage.c cnf_parse: "BOOT2 = cdrom0:\SLUS_214.47;1" -> SLUS_214.47 (PS1: BOOT, cdrom:) */
static void cnf_serial(const char *t, u32 n, char *out)
{
	u32 ps2 = disc_find(t, n, "BOOT2") < n, at, k = 0;

	out[0] = 0;
	at = disc_find(t, n, ps2 ? "cdrom0:" : "cdrom:");
	if (at >= n)
		return;
	at += ps2 ? 7 : 6;
	while (at < n && (t[at] == '\\' || t[at] == '/'))
		at++;
	while (at < n && k < 11 && (u8)t[at] > ' ' && t[at] != ';')
		out[k++] = t[at++];
	out[k] = 0;
}

/* a film's own file on a BD / DVD: its kind, or 0 (none: a data disc, or its file system is not there yet) */
static u32 disc_film(u32 base)
{
	if (base == FACE_DISC_BD)
		return disc_read("/dev_bdvd/BDMV/index.bdmv", 1) >= 0 || disc_read("/dev_bdvd/BDAV/info.bdav", 1) >= 0 ? FACE_DISC_BD : 0;
	if (disc_read("/dev_bdvd/VIDEO_TS/VIDEO_TS.IFO", 1) >= 0)
		return FACE_DISC_DVD;
	return disc_read("/dev_bdvd/AVCHD/BDMV/INDEX.BDM", 1) >= 0 ? FACE_DISC_AVCHD : 0;
}

static void disc_log_state(void)
{
	static const char *const k[] = { " kind=", " real=", " eff=", " emu=", " ret=" };
	u32 v[5];

	v[0] = dnow.kind; v[1] = dnow.real; v[2] = dnow.eff; v[3] = dnow.emu; v[4] = dnow.ret;
	log_kv(cursor, "disc", 5, k, v);
}

/* "disc name id=<id> title=<title>": printable ASCII only (others '?'), the title cut at 64 */
static void disc_log_name(void)
{
	char line[160], *p = line;
	u32 i;

	p = put(p, cursor);
	p = put(p, " disc name id=");
	for (i = 0; dnow.id[i] && i < 11; i++)
		*p++ = dnow.id[i] >= ' ' && dnow.id[i] <= '~' ? dnow.id[i] : '?';
	p = put(p, " title=");
	for (i = 0; dnow.title[i] && i < 63; i++)
		*p++ = dnow.title[i] >= ' ' && dnow.title[i] <= '~' ? dnow.title[i] : '?';
	*p++ = '\n';
	*p = 0;
	log_write(line);
}

/* The drive now, into dnow. A new disc (another real type) starts afresh: its name unread, `since` now. Its files are
   read only while no image is mounted (else /dev_bdvd holds the image's) and DISC_READS looks at most. Logs every
   change. 1 = the face's tile must change (its kind, or a name just read) */
static u32 disc_look(void)
{
	struct disc *d = &dnow;
	u32 ret, real, eff, emu, hidden, base, kind, named = 0;
	s32 n;

	ret = cobra_disc(&real, &eff, &emu);
	if (ret != d->ret || real != d->real || eff != d->eff || emu != d->emu) {
		if (real != d->real)
			d->since = tb();
		d->ret = ret; d->real = real; d->eff = eff; d->emu = emu;
		d->id[0] = d->title[0] = 0;
		d->film = 0;
		d->reads = DISC_READS;
		d->kind = 0xFFFFFFFFu;          /* logged below */
	}
	base = disc_base(real, eff, emu, &hidden);
	kind = base;
	if (base && !hidden) {
		if (base == FACE_DISC_BD || base == FACE_DISC_DVD) {
			if (!d->film && d->reads) {
				d->reads--;
				d->film = disc_film(base);
			}
			kind = d->film;         /* a BD / DVD gets a tile only once its film's file is found */
		} else if (d->reads && !d->id[0] && !d->title[0]) {
			d->reads--;
			if (base == FACE_DISC_PS3) {
				n = disc_read(SFO_PATH, sizeof disc_buf);
				if (n > 0) {
					sfo_key(disc_buf, (u32)n, "TITLE_ID", d->id, sizeof d->id);
					sfo_key(disc_buf, (u32)n, "TITLE", d->title, sizeof d->title);
				}
			} else {
				n = disc_read(CNF_PATH, sizeof disc_buf - 1);
				if (n > 0)
					cnf_serial((const char *)disc_buf, (u32)n, d->id);
			}
			named = d->id[0] || d->title[0];
			if (named)
				d->reads = 0;
		}
	}
	if (kind != d->kind) {
		d->kind = kind;
		disc_log_state();
		named = named || d->id[0] || d->title[0];
		if (named)
			disc_log_name();
		return 1;
	}
	if (named)
		disc_log_name();
	return named;
}

/* the face's tile as dnow says (the app open) */
static void disc_tile(void)
{
	face_app_disc((int)dnow.kind, dnow.id, dnow.title);
}

/* Cross on the disc's tile: the drive looked at again at once. 1 = the same disc is there: start it. Else the tile
   follows, the note line says why, the face stays. */
static u32 disc_cross(void)
{
	static const char *const k_ch[] = { " kind=", " hidden=" };
	static const char *const k_out[] = { " kind=" };
	u32 was_real = dnow.real, was_kind = dnow.kind, v[2];

	if (disc_look())
		disc_tile();
	if (dnow.kind && dnow.kind == was_kind && dnow.real == was_real) {
		v[0] = dnow.kind; v[1] = dnow.emu != 0;
		log_kv(cursor, "disc chosen", 2, k_ch, v);
		return 1;
	}
	v[0] = dnow.kind;
	log_kv(cursor, "disc out", 1, k_out, v);
	face_app_say(dnow.kind ? "That is another disc now. Press Cross again to start it." : "The disc is out of the drive.");
	return 0;
}

/* webMAN unmounts what it has mounted (its do_umount: the image out, the real disc inserted again). The bytes sent, or 0 */
static u32 wm_unmount(void)
{
	static const char *const k[] = { " sock=", " conn=", " sent=" };
	static const unsigned char to_webman[16] = { 16, 2, 0, 80, 127, 0, 0, 1 };
	static const u64 wait_send[2] = { 5, 0 };
	static const char rq[] = "GET /mount.ps3/unmount\r\n";
	u32 v[3], n = sizeof rq - 1;
	s32 sock;

	v[0] = 0xFFFFFFFFu; v[1] = 0xFFFFFFFFu; v[2] = 0;
	sock = (s32)socket(2, 1, 0);
	v[0] = (u32)sock;
	if (sock >= 0) {
		setsockopt(sock, 0xFFFF, 0x1005, wait_send, sizeof(wait_send));
		v[1] = (u32)connect(sock, to_webman, sizeof(to_webman));
		if (v[1] == 0 && (s32)send(sock, rq, n, 0) == (s32)n)
			v[2] = n;
		shutdown(sock, 2);
		socketclose(sock);
	}
	log_kv(cursor, "disc unmount", 3, k, v);
	return v[2];
}

/* a disc start that did not happen: why, then Prism again by itself, saying so */
static void disc_not(u32 at, u32 kind)
{
	static const char *const k[] = { " at=", " kind=" };
	u32 v[2];

	v[0] = at; v[1] = kind;
	log_kv(cursor, "disc gone", 2, k, v);
	open_note = "The disc could not be started. Is it still in the drive?";
	face_again = 1;
}

static u32 disc_push_kind;              /* the kind being pressed: checked once more right before exec_push */

/* right before exec_push: the same kind of disc, no image (xmb_open's guard) */
static int disc_push_ok(void)
{
	u32 real, eff, emu, hidden, base, want = disc_push_kind == FACE_DISC_AVCHD ? FACE_DISC_DVD : disc_push_kind;

	cobra_disc(&real, &eff, &emu);
	base = disc_base(real, eff, emu, &hidden);
	if (base && !hidden && base == want)
		return 1;
	disc_not(DISC_AT_PUSH, base);
	return 0;
}


/* Cross on the disc's tile, the face closed, the XMB drawing and hearing (step 9) */
static void disc_start(void)
{
	static const char *const k_ready[] = { " polls=", " real=", " eff=", " emu=" };
	static const char *const k_start[] = { " kind=", " waited=" };
	static const u32 disc_pause[4] = { 150, 100, 300, 0 };
	u32 real = 0, eff = 0, emu = 0xFFFFFFFFu, polls, v[4], waited = 0, kind;

	if (dnow.emu != 0) {                    /* an image is mounted: the XMB's disc item is the image */
		wm_unmount();
		for (polls = 0; polls < UNMOUNT_POLLS && !plugin_stop; polls++) {
			plugin_sleep(UNMOUNT_USEC);
			cobra_disc(&real, &eff, &emu);
			if (emu == 0 && real)
				break;
		}
		v[0] = polls; v[1] = real; v[2] = eff; v[3] = emu;
		log_kv(cursor, "disc ready", 4, k_ready, v);
		if (emu != 0 || !real) {
			disc_not(DISC_AT_UNMOUNT, 0);
			return;
		}
		dnow.ret = 0xFFFFFFFFu;         /* looked at afresh below (its files are the disc's now) */
		dnow.real = 0;
	}
	disc_look();
	if (dnow.real && dnow.emu == 0)         /* the XMB lists a disc some time after it went in (or webMAN put it back) */
		while (!plugin_stop && tb() - dnow.since < DISC_SETTLE_TB) {
			plugin_sleep(DISC_SETTLE_USEC);
			waited++;
		}
	disc_look();
	kind = dnow.emu == 0 ? dnow.kind : FACE_DISC_NONE;
	if (kind == FACE_DISC_PS3)              /* its PARAM.SFO opens: /dev_bdvd is there for the game */
		for (polls = 0; polls < SFO_POLLS && !plugin_stop && disc_read(SFO_PATH, 1) < 0; polls++) {
			plugin_sleep(SFO_USEC);
			waited += SFO_USEC / DISC_SETTLE_USEC;
		}
	v[0] = kind; v[1] = waited;
	log_kv(cursor, "disc start", 2, k_start, v);
	if (!kind || plugin_stop) {
		disc_not(DISC_AT_LOOK, dnow.kind);
		return;
	}
	xmb_n = 0;
	join(xmb_cmd[xmb_n++], sizeof xmb_cmd[0], "close_all_list", "");
	join(xmb_cmd[xmb_n++], sizeof xmb_cmd[0], "focus_category ", kind <= FACE_DISC_PS3 ? "game" : "video");
	join(xmb_cmd[xmb_n++], sizeof xmb_cmd[0], "focus_segment_index ", disc_seg[kind]);
	join(xmb_cmd[xmb_n++], sizeof xmb_cmd[0], "exec_push", "");
	disc_push_kind = kind;
	xmb_push_guard = disc_push_ok;
	xmb_open(disc_pause, BAR_FIRST, kind >= FACE_DISC_BD);  /* a film: its player's view comes and goes, then Prism */
	xmb_push_guard = 0;
}

static u32 face(u32 by_itself)
{
	static const char *const k_borrow[] = { " ret=", " addr=", " cont=" };
	static const char *const k_app[] = { " font=", " art=", " records=", " games=", " err=" };
	static const char *const k_face[] = { " n=", " settle=", " w=", " h=" };
	static const char *const k_pad[] = { " waited=", " why=" };
	static const char *const k_away[] = { " how=", " presses=", " polls=", " waited=", " started=" };
	static const char *const k_pads[] = { " seen=", " pressed=", " last=", " id=" };
	static const char *const k_held[] = { " after1s=", " atsend=" };
	static const char *const k_frames[] = { " n=", " avg=", " max=", " first=" };
	static const char *const k_back[] = { " ret=", " flag=", " lines=" };
	u32 v[5], presses = 0, polls = 0, how = 0, waited = 0, lines = 0, armed = 0, want = 0, said = 0, type = 0;
	u32 prev = 0, pressed, state, back, settle, taken, cont, ret, nopad = 0, frames = 0, launched = 0, still, path;
	u32 covered, started = 0;               /* mod38 */
	u64 now, t_open, t_combo = 0, t_press, t_away, t_start = 0, d0, dt, d_sum = 0, d_max = 0, d_first = 0, t_disc;
	int why, r;

	/* BACK: a face, asked for or by itself, ends the watch for an opened item: the user is in Prism again. (11-28: it
	   went on through the face and through a game started from it, asking the XMB every second while the game ran.) */
	cover_end(COV_FACE);                    /* mod38: a face while the cover is on: the cover goes first */
	boot_ev(BT_FACE, opens + 1);            /* mod39 */
	xmb_opened = 0;
	if (!reset_ok)
		return refuse(STAGE_RESET, 0, 0);
	why = pad_find(&pad);
	if (why != PAD_OK && !(by_itself && why == PAD_NO_PAD))
		return refuse(STAGE_PAD, (u32)why, pad.obj);
	taken = why == PAD_OK;

	/* 1. the block, and the app over it */
	cont = (u32)vsh_E7C34044(APP_CONTAINER);
	block = 0;
	ret = cont == 0 || cont == 0xFFFFFFFFu ? 0xFFFFFFFFu
	    : (u32)lv2sc(SC_MEM_FROM_CONT, BORROW, cont, PAGE_1M, (u64)(u32)(u64)&block, 0, 0);
	v[0] = ret; v[1] = block; v[2] = cont;
	log_kv(cursor, "borrow", 3, k_borrow, v);
	boot_ev(BT_BORROW, ret);
	if (ret != 0 || !block) {
		block = 0;
		return refuse(STAGE_MEMORY, ret, cont);
	}
	face_app_list = LIST_PATH;
	face_app_tiles = FACE_TILES;
	face_app_clock = face_clock;
	face_app_backdrop = BACKDROP_EVERY;
	path = 1;                               /* mod35: every face on the fast path (mod32's turn dropped) */
	face_app_parts = 1;
	face_app_fast = (int)path;
	r = face_app_open((void *)(u64)block, BORROW, FONT_PATH, SLIST_PATH, v);
	v[4] = (u32)r;
	log_kv(cursor, "app", 5, k_app, v);
	boot_ev(BT_APP, (u32)r);
	if (r != 0) {
		give_back();
		return refuse(STAGE_APP, (u32)r, 0);
	}
	{
		static const char *const k_lists[] = { " n=", " via=" };

		v[0] = (u32)face_app_list_n;
		v[1] = face_app_via_n;
		log_kv(cursor, "lists", 2, k_lists, v);
	}
	{
		static const char *const k_bar[] = { " n=" };
		s32 n2;

		n2 = face_bar_load2(BAR2_PATH);         /* mod33: PXB2 first, mod28's PXB1 when it does not load */
		v[0] = (u32)n2;
		log_kv(cursor, "bar2", 1, k_bar, v);
		v[0] = n2 > 0 ? (u32)n2 : (u32)face_bar_load(BAR_PATH);
		log_kv(cursor, "bar", 1, k_bar, v);
		face_app_overlay = (s32)v[0] > 0 ? face_bar_draw : 0;
		boot_ev(BT_BAR, v[0]);
	}
	disc_look();                            /* mod36: the disc in the drive: HOME's first tile */
	disc_log_state();
	if (dnow.kind)
		disc_tile();
	boot_ev(BT_DISC, dnow.kind);
	if (open_note) {
		face_app_say(open_note);
		open_note = 0;
	}

	/* 2. the XMB goes deaf (with no pad yet: in the loop, when it comes) */
	if (taken) {
		why = pad_take(&pad);
		if (why != PAD_OK) {
			give_back();
			return refuse(STAGE_TAKE, (u32)why, pad.obj);
		}
	}
	boot_ev(BT_PAD, taken);

	/* 3. the XMB stops drawing; the frame it had already handed over goes on the TV; THEN the buffer */
	cover_bufs();                           /* mod38: the two display buffers, while the XMB still flips them */
	if (cov_nbuf < 2 && boot.nbuf == 2) {   /* mod39: none seen under the boot cover: the boot's pair (logged) */
		boot_ev(BT_LEND, cov_nbuf);
		cov_buf[0] = boot.buf[0];
		cov_buf[1] = boot.buf[1];
		cov_nbuf = 2;
	}
	screen_pause(1);
	settle = screen_settle();
	screen_query(&scr);
	if (!scr.sane || !((scr.w == FACE_SW && scr.h == FACE_SH) || (scr.w == FACE_CW && scr.h == FACE_CH))) {
		give_back();                    /* the block back before the XMB draws again, as at every close */
		screen_pause(0);
		if (taken)
			pad_give(&pad);
		return refuse(STAGE_SCREEN, scr.h, scr.w);
	}
	if (boot.on)                            /* mod39: the HAND-OVER, the drawing paused and settled, the screen sane */
		boot_end(BOOT_HAND);
	boot_ev(BT_PAUSE, settle);
	opens++;
	if (opens == 1)
		screen_log(cursor, &scr);
	v[0] = opens; v[1] = settle; v[2] = scr.w; v[3] = scr.h;
	log_kv(cursor, "face", 4, k_face, v);
	t_open = t_press = t_away = t_disc = tb();

	/* 4. a frame at a time: the pad (when there is one), the app, the picture */
	for (;;) {
		now = tb();
		if (!taken) {                           /* no pad yet (mod22): a look each frame */
			why = pad_find(&pad);
			if (why == PAD_OK) {
				why = pad_take(&pad);
				if (why == PAD_OK) {
					taken = 1;
					v[0] = nopad; v[1] = 0;
					log_kv(cursor, "pad", 2, k_pad, v);
				} else if (why != PAD_READ_FAILS) {
					how = AWAY_NOPAD;
				}
			} else if (why != PAD_NO_PAD) {
				how = AWAY_NOPAD;
			}
			if (how) {
				v[0] = nopad; v[1] = (u32)why;
				log_kv(cursor, "pad", 2, k_pad, v);
				break;
			}
			nopad++;
			if (now - t_open >= IDLE_TB) {
				how = AWAY_NOPAD;
				v[0] = nopad; v[1] = PAD_NO_PAD;
				log_kv(cursor, "pad", 2, k_pad, v);
				break;
			}
		}
		if (taken) {
			pad_read(&pad);
			polls++;
			state = pad.state;
			pressed = state & ~prev;
			prev = state;
			if (pressed) {
				t_press = now;
				if (pressed & (PAD_DOWN | PAD_UP | PAD_RIGHT | PAD_LEFT))
					presses++;
			}
			if (!combo_pad(&pad)) {               /* mod37: L1 + R1 on ONE pad */
				t_combo = 0;
				armed = 1;              /* L1 + R1 that opened the face must be let go first */
			} else if (armed) {
				if (!t_combo)
					t_combo = now;
				else if (now - t_combo >= HOLD_TB) {
					how = AWAY_COMBO;
					break;
				}
			}
			if (!want) {
				r = face_bar_pad(face_pad_app(pressed));
				if (r == FACE_BAR_OPEN) {
					xmb_commands();
					how = AWAY_XMB;
					break;
				}
				r = r == FACE_BAR_USED ? FACE_DO_NOTHING : face_app_pad(face_pad_app(pressed), face_pad_app(state));
				if (r == FACE_DO_START) {
					want = 1;
					said = 0;
					t_start = now;
				} else if (r == FACE_DO_QUIT) {
					how = AWAY_QUIT;
					break;
				} else if (r == FACE_DO_DISC && disc_cross()) {
					how = AWAY_DISC;          /* mod36: the same disc is there */
					break;
				}
			} else if (pressed & PAD_CIRCLE) {      /* the start taken back */
				want = 0;
				face_app_say("Not started.");
			}
			if (want) {
				if (!(state & CANCEL_KEYS)) {
					how = AWAY_LAUNCH;
					break;
				}
				if (now - t_start >= START_MAX_TB) {
					want = 0;
					face_app_say("Not started: a button stayed down. Let go, then press Cross again.");
				} else if (!said && now - t_start >= SAY_TB) {
					said = 1;
					say_held(state);
				}
			}
			if (now - t_press >= IDLE_TB) {
				how = AWAY_TIME;
				break;
			}
		}
		if (plugin_stop) {
			how = AWAY_STOP;
			break;
		}
		if (by_itself && now - t_away >= AWAY_TB) {
			t_away = now;
			if (away_file()) {
				how = AWAY_FILE;
				break;
			}
		}
		if (opens == 1 && now - t_open >= MARKER_TB)
			marker_remove();
		if (now - t_disc >= DISC_LOOK_TB) {          /* mod36: the drive, once a second */
			t_disc = now;
			if (disc_look())
				disc_tile();
		}

		d0 = tb();
		face_app_draw((u32)((d0 - t_open) * 60 / TB_HZ), (unsigned *)(u64)scr.start, scr.pitch, scr.w, scr.h);
		dt = tb() - d0;
		if (!frames)
			d_first = dt;
		frames++;
		if (frames == 1) {                      /* mod39: the face is on the TV: the timeline out */
			boot_ev(BT_FIRST, opens);
			boot_flush();
		}
		d_sum += dt;
		if (dt > d_max)
			d_max = dt;
		plugin_sleep(dt < TB_US(FRAME_US) ? (u32)(FRAME_US - dt * 10 / 798) : 1000);
	}

	/* 5. nothing held when the XMB hears again (webMAN's start is cancelled by a held L2) */
	while (taken && pad.state != 0 && waited < RELEASE_POLLS) {
		plugin_sleep(POLL_USEC);
		pad_read(&pad);
		waited++;
	}
	still = taken ? pad.state : 0;

	/* 6. the game the app chose (its path; the app's played file counts it), before the block goes */
	if (how == AWAY_LAUNCH)
		launched = face_app_chosen(chosen, sizeof chosen, &type) == 0;
	final_name[0] = 0;
	if (launched) {                         /* mod30: the last frame, the app's own "STARTING <name>" */
		static const char *const k_final[] = { " ret=" };

		v[0] = (u32)face_app_starting(final_name, sizeof final_name, (unsigned *)(u64)scr.start, scr.pitch, scr.w, scr.h);
		log_kv(cursor, "final", 1, k_final, v);
	}

	/* mod38: the cover (the header), the drawing still paused, the canvas still in the block */
	cover_try(launched ? COVER_LAUNCH
		  : how == AWAY_DISC && dnow.kind >= FACE_DISC_PS1 && dnow.kind <= FACE_DISC_PS3 ? COVER_DISC
		  : how == AWAY_XMB && xmb_kind == FACE_BAR_APP && app_id[0] ? COVER_APP : 0,
		  how == AWAY_LAUNCH ? t_start : t_press, &scr);

	/* 7. the screen copy (first face only), the app and the block back */
	if (opens == 1)
		lines = screen_copy_to_file(&scr, FB_PATH);
	v[0] = frames; v[1] = frames ? (u32)(d_sum / frames) : 0; v[2] = (u32)d_max; v[3] = (u32)d_first;
	log_kv(cursor, "frames", 4, k_frames, v);
	{
		static const char *const k_split[] = { " ui=", " bar=", " scale=" };

		v[0] = frames ? (u32)(face_app_t_ui / frames) : 0;
		v[1] = frames ? (u32)(face_app_t_bar / frames) : 0;
		v[2] = frames ? (u32)(face_app_t_scale / frames) : 0;
		log_kv(cursor, "split", 3, k_split, v);
	}
	{
		/* mod32: the parts (the header), read before the block goes (face_app.c's totals are outside it anyway) */
		static const char *const k_p1[] = { " path=", " rect=", " tri=", " tex=", " text=" };
		static const char *const k_p2[] = { " clear=", " copy=", " full=", " rest=" };
		static const char *const k_p3[] = { " rect=", " tri=", " tex=", " text=", " full=" };
		u64 sum = 0;
		u32 k;

		for (k = 0; k < FACE_PARTS; k++)
			sum += face_app_part_t[k];
		v[0] = path;
		for (k = 0; k < 4; k++)
			v[1 + k] = frames ? (u32)(face_app_part_t[FACE_PART_RECT + k] / frames) : 0;
		log_kv(cursor, "parts", 5, k_p1, v);
		v[0] = frames ? (u32)(face_app_part_t[FACE_PART_CLEAR] / frames) : 0;
		v[1] = frames ? (u32)(face_app_part_t[FACE_PART_BGCOPY] / frames) : 0;
		v[2] = frames ? (u32)(face_app_part_t[FACE_PART_BGFULL] / frames) : 0;
		v[3] = frames ? (u32)((s64)(face_app_t_ui - sum) / (s64)frames) : 0;	/* below 0: the parts overran ui */
		log_kv(cursor, "parts bg", 4, k_p2, v);
		for (k = 0; k < 4; k++)
			v[k] = frames ? (u32)(face_app_part_px[FACE_PART_RECT + k] / frames) : 0;
		v[4] = frames ? (u32)(face_app_part_px[FACE_PART_BGFULL] / frames) : 0;
		log_kv(cursor, "parts px", 5, k_p3, v);
		for (k = 0; k < 4; k++)
			v[k] = (u32)face_app_part_n[FACE_PART_RECT + k];
		v[4] = (u32)face_app_part_n[FACE_PART_BGFULL];
		log_kv(cursor, "parts n", 5, k_p3, v);
	}
	{
		static const char *const k_heap[] = { " used=" };

		v[0] = (u32)face_app_heap_used();       /* mod34: the block's high-water mark, before it goes back */
		log_kv(cursor, "heap", 1, k_heap, v);
	}
	covered = cov.on;                       /* mod38: with a cover, the block goes back after the hand-over */
	if (!covered)
		give_back();

	/* 8. the XMB draws again, the pad goes back (never taken: one ordinary read says what the pad answers now) */
	screen_pause(0);
	if (covered) {
		cover_watch();
		give_back();
	}
	back = taken ? pad_give(&pad) : (u32)cellPadGetData(0, pad.data);
	v[0] = how; v[1] = presses; v[2] = polls; v[3] = waited; v[4] = launched;
	log_kv(cursor, "away", 5, k_away, v);
	v[0] = pad.seen; v[1] = pad.pressed; v[2] = pad.last;           /* mod37: which pads */
	v[3] = taken && pad.last < PAD_PORTS ? pad_port_id(&pad, pad.last) : 0;
	log_kv(cursor, "pads", 4, k_pads, v);
	if (how == AWAY_LAUNCH) {
		v[0] = still; v[1] = pad.state;
		log_kv(cursor, "held", 2, k_held, v);
	}
	v[0] = back; v[1] = pad_rd8(pad.obj); v[2] = lines;
	log_kv(cursor, "back", 3, k_back, v);

	/* 9. only now, with the XMB drawing and hearing again: the game (webMAN starts it through the XMB) */
	if (launched && back == 0) {
		if (type & FACE_TYPE_APP) {
			if (app_request(chosen, type & 0xFF, final_name)) {
				if (app_home_map(PRISM_DIR)) {
					app_xmb_start();        /* mod30: the XMB presses Prism's icon itself */
					started = xmb_pushed;
				} else {
					started = launch(PRISM_PLAY, type) != 0;       /* the map refused: webMAN's way (mod28) */
				}
			}
		} else {
			started = launch(chosen, type) != 0;
		}
	}
	if (how == AWAY_DISC && back == 0) {
		xmb_pushed = 0;
		disc_start();                   /* mod36: the XMB's own disc item */
		started = xmb_pushed;
	}
	if (how == AWAY_XMB && back == 0) {
		if (xmb_kind == FACE_BAR_APP && app_id[0])
			started = bar_app_open();       /* mod33: an installed app */
		else if (xmb_kind == FACE_BAR_FOLDER && xmb_n > 2)
			xmb_open(folder_pause, BAR_FIRST, 0);   /* mod33: webMAN's folder: no watch */
		else
			xmb_open(bar_pause, BAR_FIRST, 1);
	}
	if (!started)
		cover_end(COV_FAILED);          /* mod38: the start was not issued (with no cover: nothing) */
	if (opens == 1)
		marker_remove();
	return 0;
}

/* The start went well: webMAN's start-up script may load us again next time. Once. */
static void marker_remove(void)
{
	static const char *const k[] = { " ret=" };
	u32 v;

	if (marker_done)
		return;
	marker_done = 1;
	v = (u32)cellFsRmdir(MARKER_PATH);
	log_kv(cursor, "marker", 1, k, &v);
}

/* After something ran: wait for the XMB's item browser, then 1 s more. Half seconds waited, or XMB_WAIT_MAX. */
static u32 wait_for_xmb(void)
{
	u32 n = 0;

	while (n < XMB_WAIT_MAX && !plugin_stop && (u32)View_Find("explore_plugin") == 0) {
		plugin_sleep(XMB_WAIT_USEC);
		n++;
	}
	if (!plugin_stop)
		plugin_sleep(XMB_EXTRA);
	return n;
}

/* the face by itself, if the XMB is plain and no (counting) away file is there */
static u32 face_by_itself(void)
{
	u32 what, detail;
	static const char *const k_xmb[] = { " what=", " detail=" };
	u32 v[2];

	what = xmb_state(&detail);
	v[0] = what; v[1] = detail;
	log_kv(cursor, "xmb", 2, k_xmb, v);
	if (what != XMB_PLAIN)
		return refuse(STAGE_XMB, what, detail);
	if (away_file())
		return refuse(STAGE_XMB, XMB_AWAY_FILE, 0);
	return face(1);
}

/* mod39: the module's start (the header): the sign-in, the boot cover, explore_plugin, then the face by itself. 0 = a face ran */
static u32 boot_path(void)
{
	static const char *const k_off[] = { " at=", " why=", " render=", " sig=" };
	u32 u, ex, first, l1 = 0, out, r, v[4];
	u64 t_sign, t_ex = 0, t_pad, settle = 0;

	boot.why_not = BOFF_RENDER;
	u = user_now();
	boot_ev(BT_START, u);
	if ((s32)u <= 0)
		boot_bufs();                    /* nobody signed in yet: the buffers now, while the sign-in screen flips them */
	for (;;) {
		while ((s32)u <= 0 && !plugin_stop) {
			plugin_sleep(BOOT_POLL_USEC);
			u = user_now();
		}
		if (plugin_stop)
			break;
		boot_ev(BT_USER, u);
		boot.flips = 0;                 /* the window: from the sign-in seen (or the start) to the boot cover */
		boot.last_fb = rd32(FB_OFFSET_AT);
		boot.counting = 1;
		t_sign = t_pad = tb();
		ex = 0;
		first = 1;
		out = 0;
		for (;;) {
			if (plugin_stop)
				break;
			u = user_now();
			if ((s32)u <= 0) {                      /* signed out again: the sign-in is waited for again */
				boot_end(BOOT_OUT);
				boot_ev(BT_OUT, u);
				out = 1;
				break;
			}
			boot_fb();
			if ((u32)GetCurrentRunningMode() != 0) {        /* a game: the face (its own test refuses it, as mod38) */
				if (!boot.covers)
					boot.why_not = BOFF_GAME;
				boot_end(BOOT_GAME);
				break;
			}
			if (!ex && (u32)View_Find("explore_plugin") != 0) {
				ex = 1;
				t_ex = tb();
				settle = first ? 0 : BOOT_SETTLE_TB;    /* up at the sign-in (or the start): the face at once */
				boot_ev(BT_EXPLORE, first);
			}
			first = 0;
			if (!boot.on && !boot.given_up && boot.covers < BOOT_COVERS)
				boot_try();
			if (ex && tb() - t_ex >= settle)
				break;
			if (!ex && tb() - t_sign >= BOOT_EXPLORE_TB)
				break;
			if (tb() - t_pad >= BOOT_PAD_TB) {
				t_pad = tb();
				if (boot_l1()) {
					l1 = 1;
					break;
				}
			}
			plugin_sleep(boot.on ? BOOT_WAIT_USEC : BOOT_STEP_USEC);
		}
		boot.counting = 0;
		if (!out || plugin_stop)
			break;
	}
	if (plugin_stop) {
		boot_flush();
		return 1;
	}
	if (l1) {
		if (!boot.covers)
			boot.why_not = BOFF_L1;
		boot_end(BOOT_SKIP);
		boot_ev(BT_L1, 0);
	}
	if (!boot.covers) {
		v[0] = boot_ms(); v[1] = boot.why_not; v[2] = boot.v; v[3] = boot.sig;
		log_kv(cursor, "boot off", 4, k_off, v);
	}
	if (l1) {
		boot_flush();
		return 1;
	}
	r = face_by_itself();
	boot_end(BOOT_REFUSED);                 /* (a face ran: handed over already; refused: refuse() ended it) */
	boot_flush();
	return r;
}

static void plugin_main(void)
{
	static const char *const k_which[] = { " which=" };
	static const char *const k_watch[] = { " combo=", " hold=" };
	static const char *const k_reset[] = { " data=", " bss=" };
	static const char *const k_near[] = { " held=", " state=", " port=" };
	static const char *const k_combo[] = { " port=" };
	static const char *const k_mode[] = { " mode=" };
	static const char *const k_again[] = { " waited=" };
	static const char *const k_end[] = { " polls=", " fresh=", " errors=", " opens=", " refused=" };
	u32 data[PAD_WORDS], v[5], nears = 0, k, any, off, fire;
	struct wport *w;
	u32 polls = 0, fresh = 0, errors = 0, r, what, detail, mode, running = 0, watched = 0;
	long saved;
	u64 t_last;                             /* mod39 */

	boot.t0 = tb();                         /* mod39: the timeline's zero (module start) */
	/* the four imports the XMB program itself exports: each slot must point into it before any is called */
	v[0] = !vsh_desc(*(const volatile u32 *)&__slot_cellPadGetData) ? 1
	     : !vsh_desc(*(const volatile u32 *)&__slot_GetCurrentRunningMode) ? 2
	     : !vsh_desc(*(const volatile u32 *)&__slot_xsetting_CC56EB2D) ? 3
	     : !vsh_desc(*(const volatile u32 *)&__slot_vsh_E7C34044) ? 4 : 0;
	if (v[0]) {
		log_kv(cursor, "stopped: an import from the XMB program does not point into it; nothing done", 1, k_which, v);
		return;
	}

	/* the app's writable data as the loader left it (RESET) */
	saved = face_reset_save();
	reset_ok = saved >= 0;
	v[0] = (u32)saved; v[1] = (u32)face_reset_bss_len();
	log_kv(cursor, "reset", 2, k_reset, v);

	v[0] = COMBO; v[1] = WATCH_HOLD;
	log_kv(cursor, "watching", 2, k_watch, v);

	/* AWAY: a file there at loading is left over */
	away_stale = 1;
	if (away_file() == 0 && away_stale)
		log_kv(cursor, "away left over", 0, 0, 0);

	/* mod39: at loading, the sign-in, the boot cover, explore_plugin, then the face by itself (boot_path). (mod15's rule,
	   "not before the XMB is up", is kept by asking the user number only once VSH's settings object exists.) */
	if (boot_path() == 0)
		wp_from_face();

	while (!plugin_stop) {
		plugin_sleep(running ? GAME_USEC : WATCH_USEC);
		if (plugin_stop)
			break;
		watched += running ? GAME_USEC : WATCH_USEC;
		if (watched >= MARKER_USEC)
			marker_remove();
		if (face_again) {                       /* mod36: a disc start that did not happen: Prism again */
			face_again = 0;
			if (face_by_itself() == 0)
				wp_from_face();
			continue;
		}

		/* BACK: an item opened from the bar: its view must come, then go; then Prism by itself */
		if (xmb_opened) {
			static const char *const k_back[] = { " view=", " waited=" };

			what = xmb_state(&detail);
			xmb_polls++;
			if (what == XMB_VIEW_UP)
				xmb_seen = 1;
			else if (what == XMB_PLAIN && (xmb_seen || xmb_polls >= OPENED_WAIT)) {
				v[0] = xmb_seen; v[1] = xmb_polls;
				log_kv(cursor, "xmb back", 2, k_back, v);
				xmb_opened = 0;
				if (xmb_seen) {
					if (face_by_itself() == 0)
						wp_from_face();
					continue;
				}
			}
		}

		/* a game, a film, an application: hands off */
		mode = (u32)GetCurrentRunningMode();
		if (mode != 0) {
			if (!running) {
				v[0] = mode;
				log_kv(cursor, "game", 1, k_mode, v);
			}
			running = 1;
			for (k = 0; k < PAD_PORTS; k++)
				wp[k].state = wp[k].held = wp[k].best = wp[k].episode = wp[k].armed = 0;
			continue;
		}
		if (running) {                          /* it ended: Prism in front again, once the XMB is up */
			running = 0;
			boot_ev(BT_GAMEEND, 0);         /* mod39: the timeline after a game that kept the module */
			v[0] = wait_for_xmb();
			log_kv(cursor, "xmb again", 1, k_again, v);
			boot_ev(BT_AGAIN, v[0]);
			if (plugin_stop)
				break;
			if (face_by_itself() == 0)
				wp_from_face();
			continue;
		}
		if (away_stale && polls % WATCH_AWAY == 0)      /* has the left-over file gone? */
			away_file();

		/* mod37: every port, each with its own count; a port with no pad (or a failed read) forgets only its own */
		any = off = 0;
		fire = PAD_PORTS;
		for (k = 0; k < PAD_PORTS && fire == PAD_PORTS; k++) {
			r = (u32)cellPadGetData(k, data);
			if (r == PAD_IS_OFF) {          /* somebody else's menu has the pad: hands off, every port */
				off = 1;
				break;
			}
			w = &wp[k];
			if (r != 0) {                   /* no pad on this port, or its read failed: this port only */
				w->state = w->held = w->best = w->episode = 0;
				continue;
			}
			any = 1;
			if ((s32)data[0] > 0) {         /* only then does data[] hold anything new; else this port's last */
				fresh++;
				w->state = data[2];
			}
			if ((w->state & COMBO) != COMBO) {
				if (w->episode && nears < NEAR_MAX) {   /* L1 and R1 were down on this pad, and no face came of it */
					nears++;
					v[0] = w->best; v[1] = w->epstate; v[2] = k;
					log_kv(cursor, "near", 3, k_near, v);
				}
				w->episode = w->held = w->best = 0;
				w->armed = 1;
				continue;
			}
			if (!w->armed)
				continue;
			w->episode = 1;
			w->epstate = w->state;
			if (!combo_down(w->state)) {    /* with another button on this pad: not the combination */
				w->held = 0;
				continue;
			}
			if (++w->held > w->best)
				w->best = w->held;
			if (w->held >= WATCH_HOLD)
				fire = k;
		}
		polls++;
		if (off || !any) {                      /* no pad on any port, or somebody else's menu has it */
			errors++;
			if (off)
				for (k = 0; k < PAD_PORTS; k++)
					wp[k].state = wp[k].held = wp[k].best = wp[k].episode = 0;
			continue;
		}
		if (fire == PAD_PORTS)
			continue;
		for (k = 0; k < PAD_PORTS; k++) {       /* every pad's L1 + R1 must be let go before they count again */
			wp[k].armed = 0;
			wp[k].held = wp[k].best = wp[k].episode = 0;
		}
		v[0] = fire;
		log_kv(cursor, "combo", 1, k_combo, v);
		what = xmb_state(&detail);
		if (what != XMB_PLAIN) {
			refuse(STAGE_XMB, what, detail);
			continue;
		}
		if (face(0) == 0)
			wp_from_face();                 /* what the pads last told us while they were ours */
	}
	cover_end(COV_STOP);                    /* mod38: restore first; then 200 ms after the restore at the earliest */
	boot_end(BOOT_STOP);                    /* mod39: the boot cover too, by the same rule */
	t_last = cov.t_off > boot.t_off ? cov.t_off : boot.t_off;
	if (t_last && tb() - t_last < COVER_STOP_TB)
		lv2sc(SC_TIMER_USLEEP, (COVER_STOP_TB - (tb() - t_last)) * 10 / 798 + 1, 0, 0, 0, 0, 0);
	boot_flush();
	v[0] = polls; v[1] = fresh; v[2] = errors; v[3] = opens; v[4] = refused;
	log_kv(cursor, "watched", 5, k_end, v);
}
