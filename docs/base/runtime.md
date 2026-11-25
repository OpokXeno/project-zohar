# Threads, clock and float mode

`zrt` is the runtime that game code runs on. It reproduces the execution model the three games were written for, which they share because they ran on the same console: threads that run one at a time and hand over only at points the code chooses, a frame clock that counts time in display fields, and the console's rules for float arithmetic. The header is `base/include/zohar/zrt.h`, the implementation `base/runtime/zrt.cpp`. A second header, `zohar/zrt_watchdog.h` with `base/runtime/zrt_watchdog.cpp`, adds the hang watchdog, which watches the cooperative threads from outside and makes sure that a stuck game can still be ended.

Each of the three parts answers an assumption that game code makes without saying so. The code shares data between its threads without locks, because on the console only one of them ran at a time. It paces itself by counting display fields, because that is what the console's display delivered. It computes with floats that round toward zero and flush tiny values to zero, because that is what the console's processor did, and some of its results depend on it. Game memory, the other part of the execution model, is described in [game memory](memory.md).

[← Back to the index](README.md)

## Cooperative threads

A cooperative thread runs until it gives up control itself. Nothing pre-empts it. The games were built on that: a thread could read a value, compute and write it back without any lock, because no other game thread could run in between. A port that ran those threads freely in parallel would have to find and protect every such place, and would never be sure it had found them all.

The base keeps the original rule instead. Each game thread is an ordinary operating system thread, and the threads pass a baton. Exactly one holds the baton and runs. The others wait on a condition variable, sleeping in the kernel and using no processor time. A thread passes the baton on by calling `zrt_coop_yield`, which wakes the next thread in order and blocks until the baton comes back.

The game's code runs on these threads unchanged in its structure. A game creates its threads with `zrt_coop_create(count, entries, stack_sizes)`, one entry function per thread, and they wait until `zrt_coop_run` starts them. Its own call that meant "let the next thread run" becomes `zrt_coop_yield`. For example, Episode I creates four threads in `x1_xglThreadInitial` (`games/x1/src/main/xgl_thread.c`) for drawing, file service, the studio and the game's control, and its sleep call `x1_xglSleep` is `zrt_coop_yield`. The stack sizes are accepted and ignored: the system's default stack is larger than any a console thread had.

### Rounds and the main turn

The order is fixed. Thread 0 runs first, then thread 1 and so on to the last thread, which completes a round. `zrt_coop_set_main_turn(c, turn, user)` adds one more turn at the end of each round, taken by the thread that called `zrt_coop_run`. That thread is the main thread of the program, and it is the only thread where the platform's window events may be handled. The turn function runs there while every cooperative thread waits. Then thread 0 starts the next round.

The main turn is how the program meets the game. Window events, input, the debug panels (the code calls them the overlay, `zdbg_overlay`), captures and the settings are all handled in it, in the program's `service` function ([the base](README.md) walks through one turn). Because no game thread runs during the turn, anything done there sees the game between two rounds and needs no lock either.

```text
         round k                                round k+1
 ┌──────────┬──────────┬─────┬──────────┬─────────────┬──────────┬───
 │ thread 0 │ thread 1 │ ... │ thread n │  main turn  │ thread 0 │ ...
 └──────────┴──────────┴─────┴──────────┴─────────────┴──────────┴───
   each runs until zrt_coop_yield          on the main thread,
                                           every game thread waits
```

`zrt_coop_run(c)` hands the baton to thread 0 and then only waits, taking the main turn whenever a round ends. It returns once some thread calls `zrt_coop_request_exit(reason)`, with the reason of the first request. Called from a cooperative thread, the request does not return: the thread parks. `zrt_coop_current` returns the index of the calling cooperative thread, or -1 on any other thread, and `zrt_coop_rotations` counts the hand-overs so far.

### No unwinding

When a run ends, the cooperative threads are never unwound. A thread that finds an exit request at its next yield parks for good, and `zrt_coop_run` detaches them all before it returns. An entry function that returns passes the baton on permanently and parks its thread as well.

Unwinding would mean returning through game code that was written never to return, with locks, static state and half-finished work in unknown condition. The base avoids the question: a session ends with its process, and the parked threads go with it. This is one reason the launcher starts every session as a process of its own ([game module interface](game-module.md)).

### Watching from outside

Two calls exist for code that watches the game from another thread. `zrt_coop_holder` returns who holds the baton now: the index of a cooperative thread, `ZRT_COOP_MAIN_TURN` while the main thread has its turn, or -1 when no threads run. It may be called from any thread and reads one atomic value.

`zrt_coop_set_idle(period_ns, idle, user)` deals with a game thread that does not hand over for a long time. While the main thread waits for a round that has lasted longer than the period, it calls `idle` on itself, and again every period until the round ends. The function may look at the platform's events, but it must not touch anything the cooperative threads use. The program uses it to notice the window's close button while a game thread is stuck (see [the hang watchdog](#the-hang-watchdog)).

## The frame clock

The console's display showed interlaced pictures: each frame on screen was made of two fields, half-pictures of alternating lines, shown at 59.94 fields per second for the games' region. Games counted time in those fields. A game that ran at 30 logic frames per second spent two fields on each frame, and code that waited "until the next vertical blank" waited for the next field. The frame clock reproduces that timing on a machine whose display runs at any rate.

A game calls `zrt_clock_wait_frame(fields_per_frame, &late)` once per logic frame. The call blocks, without spinning, until the frame that began at the previous call has lasted the number of fields asked for. The field period defaults to 1001/60000 seconds (59.94 fields per second). The program sets it from the first disc's `field_rate_millihertz` in the game module's descriptor, and the display code sets it again from the `video.field_rate` setting, which offers the console rate or exactly 60 ([running the program](../guide/running.md)).

### A grid of fields

The clock keeps frames on a grid of field boundaries rather than measuring each frame from the end of the last. On the first call after a start, a restart or a change of mode, it returns at once and takes the present time as the frame start. On later calls, when the deadline (the frame start plus the asked fields) is still ahead, it sleeps until the deadline, and the next frame starts exactly there. Sleep overshoot does not accumulate, because each deadline is computed from the previous deadline and not from the moment the sleep ended.

When the work was late, the clock does not try to catch up by shortening the next frame. It stores in `*late` the number of extra fields that went by (at most 1000), and the frame ends at the next field boundary after the present time. That is how a late frame behaved on the console: it missed its field and waited for the next one. After more than 30 extra fields, which only a long load or a stall produces, the clock starts over from the present time instead of keeping the old grid. `zrt_clock_restart` forgets the previous frame's start on purpose, after a pause or a long load, so that the frame after it is not counted as late.

`zrt_clock_wait_field(&late)` lengthens the frame that the last wait ended by one more field, the same way, without counting a new logic frame. It serves games whose frames must end on a field of a given parity. Episode I is an example: its frames start on an even field, so a frame that ends on an odd field after a late frame waits one more.

### Modes

The clock has four modes, set with `zrt_clock_set_mode`. A change of mode forgets the previous frame's start, because the time base changes.

| Mode | Time base and behaviour |
| --- | --- |
| `ZRT_CLOCK_TIMER` | The monotonic clock, with sleeps through `zp_sleep_until_ns`. The default |
| `ZRT_CLOCK_DISPLAY` | Meant to follow presentation. No presenter reports to the clock, so it behaves as the timer mode, and no code sets it |
| `ZRT_CLOCK_AUDIO` | The audio source's played time, set with `zrt_clock_set_audio_source`. The audio position moves in device blocks, so the wait is done in timer sleeps of at most 1 ms until the position passes the deadline. Without a source it uses the timer |
| `ZRT_CLOCK_STEP` | Deterministic. Nothing waits and no frame is late. Each call adds the asked fields times the period to `zrt_clock_step_ns` |

The audio mode exists for movies, whose pictures must stay with their sound even when the sound device's clock drifts against the system's. For example, Episode I's movie player switches to it while a movie's sound plays, and back afterwards.

The step mode is the base of deterministic runs (`--step`). The session sets it in `app_run_session`, and from then on the clock reads no wall time at all. The frames, their count and `zrt_clock_step_ns` depend only on the calls. The step time stands in for the wall clock: the main turn mixes exactly that much sound and moves the fixed date by it, so a deterministic run has the same sound and the same date every time ([automated runs](../guide/automated-runs.md)).

### What the clock reports

The clock counts what it sees, for the performance statistics and the debug panels:

- `zrt_clock_frame_count` is the number of logic frames since the start, one per `zrt_clock_wait_frame`.
- `zrt_clock_frame_fields` is the number of fields the last logic frame asked for, 2 for a game at half the field rate.
- `zrt_clock_take_work_us` moves out the work time of each logic frame since the last call, in microseconds: the time from the end of the previous frame's wait to the start of its own, which is what the frame cost without the pacing. The clock keeps the last 8192 between calls.
- `zrt_clock_counters` fills a `ZrtClockCounters` with running totals: frames, late frames and the extra fields they lasted, slow frames (whose own work took longer than the fields they asked for), restarts, the last work time and its budget, the speed and the pause state. The totals are read without being reset, so any number of watchers can follow them by differences.

A late frame and a slow frame are different things. A frame is slow when its own work exceeded its budget. It is late when its wait began after its deadline, which can also happen when the work was quick but the thread was not scheduled in time. The Performance panel shows both.

## Game speed

The program can run the game slower or faster, pause it between two logic frames and let it run a given number of frames, without the game knowing. These calls back the Speed panel and the `speed.*` debug actions (`app/debug_wiring.cpp`), the F5 to F8 keys while the tester tools are on, and the player's fast forward and battle speed.

The game has one speed, and three layers ask for it. `app/speed_control.cpp` is the only caller of `zrt_clock_set_speed` and combines them at the program's turn: the debug layer (the Speed panel, its keys and the `speed.set` action) wins while it is set; otherwise the player's battle speed (`speed.battle`) applies while the game says a battle runs (`ZGameModule.in_battle`), and the player's fast forward (a program control, factor `speed.fast_forward.factor`) applies while it is held or switched on. When both of the player's layers ask, the faster counts. The Speed panel shows the clock's real speed with a line that says which layer set it. In a step run and in a replay the player's layers are not started, so they never change a deterministic result.

The present interval follows the speed: faster than normal, the game makes more pictures than the display shows, and those that come within three quarters of the period of the pictures at the normal speed (at most one field) after the last one shown are drawn but not shown. At 240 pictures a second the display still gets 240 at double speed. A movie with sound puts the clock in its audio mode, which keeps the pace of the sound, so the speed layers do not act on it while it plays.

`zrt_clock_set_speed(percent)` sets the speed in percent of the normal pace, from 10 to 1000 (`ZRT_SPEED_NORMAL` is 100). A frame still asks for its fields, and the timer waits for fields that are shorter or longer. Only the timer and display modes change speed. The step mode has no waiting to change, and the audio mode keeps the pace of the sound it follows. `zrt_clock_set_paused` pauses and resumes, and `zrt_clock_step(frames)` lets that many more logic frames run and then holds again, pausing first if the game was running. `zrt_clock_holding` is true while the game is paused and the frames a step allowed have run.

The clock does not stop anything itself. The program asks `zrt_clock_holding` at its main turn and, while it is true, keeps the turn going without returning to the game threads: it takes events, keeps the debug panels usable and shows the last picture again about sixty times a second. Every change of speed or pause restarts the clock, so the first frame after it never counts as late.

## The step service

A game written for a fixed number of logic frames per second can be shown at a higher rate in two ways. One draws extra pictures between two finished logic frames by blending them, which costs a frame of delay and guesses what lies between. The base takes the other way: the game itself advances in smaller steps, so every picture is one the game worked out. `zohar/zstep.h` (`base/runtime/zstep.cpp`) holds the arithmetic of those steps and knows nothing of any game.

Time is counted in logic frames. A rendered frame lasts dt logic frames, with dt above 0 and at most 1. `zstep_set_rates(logic, picture)` takes both rates in millihertz, and dt is their ratio, so any picture rate works, not only whole multiples of the logic rate. The position inside the current logic frame, the phase, is an integer in units of the picture rate and does not drift. A loop of a game whose logic frames last longer or shorter than the others says so with `zstep_set_logic_length(num, den)`: a logic frame then lasts num / den periods of the logic rate (Episode II's title runs logic frames of three fields where its rate counts two, 3 / 2), the rendered frames keep the picture rate, and the counts of frames and logic frames go on. `zstep_frame_millionths` gives the length of a rendered frame of the picture rate in millionths of a logic frame.

A rendered frame is advanced in one or two pieces. `zstep_frame_begin` returns them. When the start of a logic frame falls inside the rendered frame, the frame is split there: one piece up to the boundary and one piece from it. A piece that starts on a boundary carries `tick`. A game's code is then of two kinds:

- Continuous code advances by a piece's dt on every piece: motion, cameras, physics, effects.
- Tick code runs only on a piece with `tick`, so once per logic frame and exactly on the boundary: script machines, timers, decisions, random rolls, events of one frame.

A game moves its systems from tick code to continuous code one at a time, and a loop that knows nothing of the service begins whole logic frames with `zstep_frame_whole`. With equal rates every frame is one piece with dt 1.0 and `tick`, and `x * dt` is x: the arithmetic of the original rate is untouched. The helpers keep that property. `zstep_blend(k, dt)` converts the factor of `x += (target - x) * k`, `zstep_decay(k, dt)` the factor of `v *= k`, and `zstep_fall(v, a, dt)` gives the distance that `v += a; p += v` covers in dt so that the positions on logic frame boundaries are the original's. Each returns the original constant at dt 1.

A picture rate that nothing fixes (`zstep_set_measured`) has no ratio to work from: the game measures what each frame lasted and begins the next with `zstep_frame_begin_measured`, in millionths of a logic frame. The same call serves the frames of a fixed rate after one that came late: they take their share and the time that was lost on top of it, so that the game keeps pace with the clock and with the sound.

The frame clock has the matching waits. `zrt_clock_wait_span(fields, num, den, tick, &late)` waits for num / den of a frame of that many fields, counts a logic frame only when `tick` is set, and returns what the frame lasted in millionths of a whole frame: its share when it ended on time, more when it was late. `zrt_clock_mark_span` ends a frame without waiting and returns its length, for the rate without a limit. The game module's descriptor says how many fields a logic frame has (`ZGameModule.fields_per_frame`), and the display code sets the rates from the `video.frame_rate` setting ([running the program](../guide/running.md)).

`tests/test_zstep.cpp` checks the pieces at equal rates, at twice the logic rate, at a rate that is no multiple of it, with logic frames of another length, after a whole frame and with measured frames, and the helpers.

## Float mode

The console's processor computed single-precision floats with rounding toward zero and flushed tiny (denormal) results to zero. A PC processor rounds to nearest and keeps denormals by default. Most results agree, but not all, and game logic that compares, accumulates or converts floats can take another path when the last bit differs. The runtime therefore runs game code with the same rules where the host processor can provide them. Episode I's use of these rules is described in [math](../x1/math.md).

`zrt_float_mode_enter` sets the calling thread's float control: rounding toward zero and flushing tiny results to zero. Every cooperative thread enters the mode before its entry function runs, so game code never runs without it. How the mode is set depends on the processor:

| Processor | How the mode is set |
| --- | --- |
| x86 and x86-64 | The SSE control register (`_mm_setcsr`): round toward zero, flush to zero, and treat tiny inputs as zero |
| 64-bit ARM | The `fpcr` register: round toward zero and flush to zero |
| Other | `fesetround(FE_TOWARDZERO)` only, without flushing |

`zrt_float_mode_suspend` returns to ordinary rounding without flushing and returns a token, and `zrt_float_mode_resume(token)` restores the saved state. The pair exists because the console did its double-precision arithmetic in software, with ordinary rounding. A game's replacements for those routines suspend the mode around each operation. `zrt_float_mode_active` tells whether the calling thread is in the mode. It reads the control register and is cheap enough to check once per call of a stage, not once per value.

`zrt_float_to_int(value)` converts a float to an integer the console's way: toward zero, saturating at the limits, with not-a-number giving the largest value of its sign bit. A plain C cast is undefined for those inputs and gives a different result on x86.

### The float trap

`zrt_float_trap_start`, called before the threads are created, makes every cooperative thread stop at an invalid float operation (0 / 0, infinity times 0, a comparison with a not-a-number) and at a division by zero. The signal handler records the address, the kind, the operation and the callers of the first time, lets the one instruction give its ordinary result and goes on, so the run computes what it would without the trap. `zrt_float_trap_sites` gives the places met so far. A thread that a game thread starts inherits the processor's setting and is let go at its first exception. `zrt_float_mode_suspend` turns the stops off, because a not-a-number is an ordinary value of the console's double precision library. The trap exists on Linux on x86-64, and `zrt_float_trap_start` returns false elsewhere. [The float checks](../guide/checks.md#the-float-checks) describe its use.

## The hang watchdog

A game stuck in a loop of its own code never yields, so the main turn never comes. Nothing in the program notices: the window freezes, a terminate signal is turned by the platform library into a quit event that nobody reads, and the close button does nothing. The hang watchdog in `zohar/zrt_watchdog.h` is a thread of its own that notices this state, reports what it can see of it, and makes sure that a process stuck there can still be ended.

### Beats and hangs

The main turn calls `zrt_watchdog_beat` once per turn, a single relaxed store. The watchdog thread looks a few times a second (every 250 ms by default). When no turn has come for the hang time (10 s by default), it gathers what it can tell from outside into a `ZrtWatchdogInfo`:

- how long it has been since the last turn,
- who holds the baton (`zrt_coop_holder`): a game thread by index, the main turn itself, or nobody,
- the last state text the program gave it with `zrt_watchdog_set_state`, a short line such as "field cf0210",
- the long work declared at that moment, if any,
- on Linux with the GNU C library, the stack of the thread that holds the baton.

It writes this to the log on the `watchdog` channel, calls the configuration's `on_hang`, and flushes the log files. It reports each hang once, and when a turn comes again it logs how long the hang lasted and calls `on_resume`.

The stack is taken by sending the stuck thread a real-time signal whose handler writes its own return addresses with the C library's `backtrace`. The watchdog finds the thread by its name (`game-N`, see [platform](platform.md)) in `/proc/self/task`. Each line names the module and the offset in it, which `addr2line -f -C -e MODULE OFFSET` turns into a source line. On other systems the stack field stays empty and the log says so.

The watchdog stays quiet in several cases. It is armed only by the first turn, because the start of a session may take long. It does not count time inside declared long work, opened with `zrt_watchdog_busy_begin(why)` and closed with `zrt_watchdog_busy_end`. The program declares the pause while the window has lost the focus this way. It does not report while reporting is off (`zrt_watchdog_set_reporting`, or `report_hangs` false in the configuration), which is the case in deterministic runs and replays, where a slow machine must not change the outcome. It does not report while a debugger is attached to the process (`zrt_debugger_attached`, which reads `TracerPid` on Linux and asks `IsDebuggerPresent` on Windows), because a developer stopped at a breakpoint is not a hang. Finally, the configuration's `may_report` can veto a report, which is how the `hang` detector's switch in the debug panels turns reports off.

### Ending on request

The second duty works in every kind of run, deterministic ones included. With `catch_signals` set, the watchdog installs handlers for the terminate and interrupt signals on Linux and macOS. A handler records the request and then calls the handler that was there before, which is the platform library's, so the ordinary way out (a quit event read by the next main turn) is still tried first. When the signal had no handler before, it ends the process at once as it always did.

`zrt_watchdog_request_end(why)` records the same kind of request from code. While a game thread does not hand over, the main thread is not idle: it waits inside `zrt_coop_run`. The program installs an idle function with `zrt_coop_set_idle` that looks once a second with `zp_quit_waiting` for a quit among the platform's pending events, and turns the window's close button into such a request.

When a request is pending and no turn has come for the grace time after it (5 s by default), the watchdog logs what it knows, calls `on_end`, flushes the logs and the standard streams, and ends the process at once without unwinding, with exit status `ZRT_WATCHDOG_EXIT_STATUS` (3). An automated run that hangs therefore ends with a recognisable status and a log that says where it was.

### How the program uses it

The session starts the watchdog with the detectors (`zdbg_base_watchdog_start`, called from `app/detector_wiring.cpp`), with hang reports on except in deterministic runs and replays. A hang becomes a problem of kind `hang` in the problems hub, with the seconds, the thread and the game's last state ([problems and reports](problems-and-reports.md)). The state text comes from the game module's `state_text` hook, or from the part of its `stats_text` line before the bar, read every fifteen turns. At the end of a session the program logs the longest wait between two main turns and the number of hang reports. The developer action `base.test_hang seconds=N` holds the main turn in a loop on purpose, to see the watchdog at work.

`zrt_watchdog_stats` fills a `ZrtWatchdogStats` with whether the watchdog runs, the number of hangs reported, the longest gap between two turns and the current gap. Every function may be called from any thread, except `zrt_watchdog_stop` and `zrt_watchdog_set_state`, which are for the main thread.

## Rules

- Game code on a cooperative thread needs no locks for game state, because only one such thread runs and the main turn runs only while all of them wait. Code on any other thread (the file workers, the render thread, the audio thread, the watchdog) must not touch game state.
- A thread that never yields stops the game. Nothing pre-empts it, and only the watchdog can end the process then.
- The clock's settings are protected by a mutex and its counters are atomic, so the clock functions may be called from any thread. `zrt_clock_wait_frame` and `zrt_clock_wait_field` are meant for one caller.
- Nothing spins. Every wait is a kernel sleep, a condition variable or a precise delay of under half a millisecond.
- In the step mode the clock reads no wall time.

## How it is checked

Unit tests run cooperative threads with a main turn for many rounds and check the order, the exit, the float mode on each thread and that processor time stays near wall time. Others check the clock's grid, lateness and step mode, the game speed with pause and step, and the watchdog's reports and end on request with simulated exits. A short session of the real program runs the game's threads for a few frames ([automated checks](../guide/checks.md)).
