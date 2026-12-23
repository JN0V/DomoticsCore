# On-device harness

Three scripts for running the shipped examples on real boards and reporting what
actually happened. Written for the 2026-08-27 real-conditions campaign, which
climbed from `01-CoreOnly` to `FullStack` on a `nodemcuv2` and an ESP32
WROOM-32D and produced SEC-9, CI-14 and DOC-1.

Nothing here runs in CI. CI proves the examples compile; these prove they work.

## `readserial.py`

Reset a board into its application and capture serial output.

```
python3 tools/on-device/readserial.py /dev/ttyUSB0 45 [--quiet-stop 5]
```

`pio device monitor` needs a TTY, which a non-interactive agent does not have.
More usefully, this **reads the ESP32-CAM**, which `pio test -e esp32cam` cannot:
for a normal application boot GPIO0 must be HIGH as reset rises — `DTR=False`,
then pulse `RTS`. The esptool sequence does the opposite and lands in the
bootloader, which is why that board comes back in `DOWNLOAD_BOOT`.

Note that PlatformIO filters serial down to Unity lines, so anything a test
prints outside an assertion message is invisible through `pio test`. Read the
port directly when the output matters.

## `run-example.sh`

Build, flash and capture one example on one board.

```
tools/on-device/run-example.sh DomoticsCore-Wifi/examples/BasicWifi esp8266dev /dev/ttyUSB1 40
```

Puts the repository root on the include path so examples pick up an untracked
`secrets.h` through `__has_include`. Logs land beside the script as
`log-<example>-<env>.txt`.

## `webui_settings_refusal_check.py`

Type a value into one settings field with a real browser, and report what the
device stored and what the page said.

```
uv run --with playwright tools/on-device/webui_settings_refusal_check.py \
    http://<ip> mqtt_settings port 65536 /tmp/out
```

A native suite asserts the handler's answer; it cannot show whether the refusal
reaches the person typing. `app.js` turns an `"error"` key into a blocking alert
and otherwise leaves a text field alone, so "refused" and "silently refused"
look identical until a browser drives the page. The stored value is read back
from `/api/ui/updates`, never from the DOM: a field that merely redrew must not
pass for one that never moved.

**A field carries the schema's placeholder until the first SSE tick redraws it**
— about five seconds after load. Editing before that makes a `fill()` of the
stored value a no-op change, so nothing is posted and the run measures nothing
while looking like a clean negative. The script waits for the field to show the
stored value before it edits; that wait is the whole reason two measurements had
to be thrown away.

Two paths, because a refusal travels differently on each. `--mode save` (the
default) drives a Settings card through its Edit/Save buttons. `--mode change`
drives a card that has no Save button — a dashboard card, or one declared
`alwaysInteractive` — where the listener posts as soon as the value leaves the
field; with `--click` the field is a button and nothing is typed:

```
uv run --with playwright tools/on-device/webui_settings_refusal_check.py \
    --mode change --click http://<ip> ota_unified start_update clicked /tmp/out
```

A button stores nothing of its own, so `--watch` names the field to read back
instead — the action's result, wherever it lands:

```
uv run --with playwright tools/on-device/webui_settings_refusal_check.py \
    --mode change --click --watch scan_result \
    http://<ip> wifi_scan scan_networks clicked /tmp/out
```

The report says what the page showed: the message under the field
(`field_error`), the card banner (`card_error`) and any modal (`dialogs`) —
**that last one is the discriminator**, since a refusal drawn on the field
raises none. `page_updates_after_answer` counts the page's own updates after the
action (SSE messages, or polls on a board that fell back to polling) and is
context rather than evidence: this probe accepts a dialog the moment it opens,
so a modal never holds the page *here* the way it holds a person. A run that
issued no POST to `/api/ui/action` exits non-zero rather than printing a clean
report about a value the page never sent. `/api/ui/updates` is behind
`enableAuth` and this probe does not authenticate; it says so and exits non-zero
rather than reporting a 401 as a crash, as it does for every case where the
measurement could not be taken.

## `webui_check.py`

Drive a WebUI with a real browser and report console errors, failed requests and
per-response status.

```
uvx --with playwright python tools/on-device/webui_check.py http://192.168.1.224/ /tmp/out --click-toggles
```

Needs `uvx --from playwright playwright install chromium` once.

Loading a page is not evidence, which is the reason this exists rather than a
`curl`. It asserts the body rendered something, so a blank page served with 200
cannot pass — and the toggle click is driven through the visible label, because
these are styled toggles whose real `<input>` is hidden and times out.

**Wait long enough.** The dashboard populates from an SSE broadcast that fires
roughly every 5.4 s. A three-second screenshot shows every field empty and looks
exactly like a broken dashboard; it cost an afternoon before the cause turned out
to be impatience. The default wait is 18 s for that reason.

## `ota_upload_check.py`

Drive a real `POST /api/ota/upload` and check what the device reports back.

```
python3 tools/on-device/ota_upload_check.py http://192.168.1.218 firmware.bin
```

TEST-8, hole 4. Every OTA test in the repository calls `beginUpload()` directly,
so nothing had ever constructed an HTTP request or seen a `multipart/form-data`
envelope — which is how SEC-9 stayed invisible to 54 native tests and 19
on-device ones until somebody uploaded a file by hand.

**The load-bearing case is the refused upload, not the accepted one.** A valid
image sent with a deliberately wrong digest is refused at the hash check, which
sits *after* SEC-9's narrowing and *before* the commit — so the device stays up,
does not reboot, and `/api/ota/status` remains readable. Measured on a
`nodemcuv2` against builds with and without the fix:

| | announced `Content-Length` | `total` reported |
|---|---|---|
| with SEC-9 | 475452 | **475264** — the firmware |
| without | 475452 | **475452** — the envelope |

`downloaded` reads 475264 either way and proves nothing here: a refused digest
never reaches `finalizeUpdateOperation()`, so it never hits the assignment that
would have overwritten it. Only `total` discriminates, and the script says so.

`--no-token` sends without the SEC-10 CSRF token: the expected result is a
403 before anything OTA-shaped runs, and that IS the check.

`--disconnect-at N` is BUG-35's check: it sends the headers and N bytes of
the multipart body over a raw socket, then closes abruptly (SO_LINGER 0 →
RST, the shape of the accident that filed the bug). The device must end in
`state=error` with the disconnect reason and accept a follow-up upload —
before the fix it froze in `downloading` and refused every retry with
"Upload already in progress" until a power-cycle. Note that `total` reads
the ENVELOPE size on an abort, by design: the SEC-9 narrowing runs at
finalize, which an abort never reaches — that is not a SEC-9 regression.
The follow-up upload deliberately carries a wrong digest so it is refused
at the hash check without rebooting anything: "SHA256 mismatch" is the
pass, "already in progress" is the lock.

`--silence SECONDS` is BUG-37's check: it streams the body over a raw socket
with a small send buffer (4 KB asked for, 8 KB after Linux doubles it), waits
until `ss` reports nothing unsent or unacked, goes completely quiet for
SECONDS at `--silence-at` (default 200 000), then finishes. The upload must survive — ESPAsyncWebServer arms a 3 s receive-idle
timeout on every client and clears it only when a response starts, so before
the fix it ran for the whole body, and a client in TCP retransmission backoff
is quiet for longer than that on an ordinary WiFi link. Measured on the
WROOM-32D and the nodemcuv2: four seconds of silence killed the upload every
time on unfixed code, and on the WROOM five uploads in six had died the same
way with no help at all. It needs `ss` (iproute2) and refuses to run without
it, or with `--silence-at` past the end of the body — both would be a pause
that proves nothing.

**The drain step is the check.** A first version paused without it and
passed against unfixed code: the kernel kept sending its 36 KB buffer and the
device never saw the silence. `--silence 35 --expect-abort` is the other
half — the device must still close and abort the update once the configured
`uploadIdleTimeoutSec` (30 s) has passed, or a client that vanishes without a
reset would hold the update open, which is BUG-35's lock through another
door. The script watches the socket during the silence and **measures when
the close arrives**; `--expect-abort` passes only if that lands within half
a second under `--idle-timeout` (default 30) to two seconds over it, so
unfixed code, which closes at about 3.5 s, fails it too. Measured: 29.9 to
30.1 s on both boards at the default, 4.9 s on a build with the field set to
5 — the device stamps its clock at the last packet it processed, a tenth
before this side has seen its queue empty. A close that arrives before the silence
began is reported as "the check never ran", not as a verdict. Both modes use
a wrong digest, so a completed upload is refused at the hash and nothing
reboots.

**Nothing else exercises this.** `OTAWebUI.h` is compiled by no test and CI
runs nothing on a board, so `--silence 4` and `--silence 35 --expect-abort`,
on one board of each family, are the two runs a PR that touches the upload
handler has to show.

`--commit` also sends a correctly-hashed copy, which the device installs and
reboots into. Uploading the image the board is already running makes that safe
and repeatable.

**It requires the device to stop answering before it answers again.** Waiting
only for a reply would pass just as well if the device had never rebooted — it
answers throughout. Verified by setting `autoReboot = false` in the example and
watching the check fail with *"the device never stopped answering"*.

### A staged eboot command outlives a serial reflash

After any successful upload on an ESP8266 the bootloader is armed, and it acts on
the **next reset** — including the one `esptool` performs at the end of a serial
flash. So the sequence

```
upload firmware A over HTTP   (staged, device does not reboot)
flash firmware B over serial  (written, then reset)
```

leaves the board running **A**, not B: eboot copied the staged image over the one
just written. It looks exactly like a flash that silently did not take, and the
build log says SUCCESS.

Flashing a second time works, because the command was consumed by the first
reset. Cost two flashes and one wrong conclusion on 2026-08-27 before
`/api/ota/status` was asked what the device thought its own config was.

Needs `DC_OTA_PREFER_STA` in `secrets.h` and `OTAWithWebUI` flashed, so the
endpoint is on the LAN rather than behind the device's own access point.

## Credentials

Put a `secrets.h` at the repository root — it is gitignored:

```c
#define DC_WIFI_SSID     "..."
#define DC_WIFI_PASSWORD "..."
#define DC_MQTT_BROKER   "192.168.1.253"
#define DC_MQTT_PORT     1883
#define DC_MQTT_USER     ""
#define DC_MQTT_PASSWORD ""
// #define DC_OTA_PREFER_STA   // OTAWithWebUI: join a network instead of serving an AP
```

Emptying `DC_WIFI_SSID` puts every example back into access-point mode at once.

**Verify the file is actually read.** Every example falls back to a placeholder
through `#ifndef`, so a build that merely succeeds proves nothing — it may have
compiled the placeholder and be testing AP mode while you believe you are testing
WiFi. Drop a `#error` into `secrets.h` and confirm the compiler reports it from
the root path.

## Identify the board before assuming

Both FTDI adapters take `/dev/ttyUSB*` in plug order.

```
ls -l /dev/serial/by-id/
esptool --port /dev/ttyUSB0 chip-id
```

The port is `root:dialout` and a process only picks up group membership at
start, so a shell opened before that change cannot open it —
`sudo chmod 666 /dev/ttyUSB0` unblocks it until the next replug.

## `console_cmd.py`

Send one RemoteConsole command over Telnet and print the reply.

```
python3 tools/on-device/console_cmd.py 192.168.1.224 bootdiag
python3 tools/on-device/console_cmd.py 192.168.1.224 "crash abort" --expect-drop
```

OBS-3's board checks: `crash <kind>` kills the device on purpose — the
connection drops, which `--expect-drop` treats as the pass — and `bootdiag`
on the next boot prints what the flight recorder kept: the death, its
phase, the heap minimum since the last tick, the callback's registers on
ESP8266, the failed-allocation group (OBS-4) and the fast ring. Three kinds
the firmware survives, from OBS-4: `nothrow` (a 1 MiB request that fails —
the ESP32 heap hook fires, the ESP8266 latch takes it at the next sample;
`bootdiag` in the same run then shows `this boot: failed allocs N`, one more
than before),
`squeeze` (holds heap in 1 KB / 4 KB chunks until about 12 KB stays
allocatable: a leaking device an hour before it dies) and `release`. The
console answers `done:` for those rather than `crashing:`. The `crash`
command exists only in builds made with
`-DDOMOTICS_ENABLE_CRASH_COMMANDS=1` (`EXTRA_BUILD_FLAGS` for
`run-example.sh`, or `PLATFORMIO_BUILD_FLAGS`); no shipped environment has
it. A device that reboots faster than its WiFi rejoins answers
"connect failed" for a few seconds — wait, do not conclude.

## `crash_check.sh`

One death, checked end to end:

```
tools/on-device/crash_check.sh /dev/ttyUSB1 192.168.1.218 oom
```

Holds the serial port across the death, sends `crash <kind>` (or `reboot`),
waits for the console to come back, reads `bootdiag` and greps it for the
line that death must produce — the defaults are the campaign's measured
values per kind, and a fourth argument overrides them (on ESP32 every panic
is "unexpected reset": pass that). Exit 0 is the pass; the serial capture and
the `bootdiag` text land under `$CRASH_CHECK_OUT` (default `/tmp/crash-check`).
Loop it over `abort oom null swdt hwdt reboot` on an ESP8266, `abort null
hang restart reboot` on an ESP32. `nothrow` is the no-drop kind (OBS-4): the
script sends it without expecting the connection to fall, reads the same
run's `bootdiag` before and after and passes on a count one higher; the
serial capture keeps the diag profile's `:oom(...)` line. `squeeze` and
`release` pass on the console's `done:` reply.

## `read_noreset.py` and `read_acm.py`

Two readers the OBS session (2026-09-05) needed and `readserial.py` cannot be:

```
python3 tools/on-device/read_noreset.py /dev/ttyUSB0 15   # do NOT reset: soak checks
python3 tools/on-device/read_acm.py     /dev/ttyACM0 60   # USB-Serial-JTAG (ESP32-C3)
```

`read_noreset.py` asserts DTR and RTS together before opening, which keeps EN
high on the NodeMCU-style auto-reset circuit — that is how the one-hour soak
read three boards without restarting them. `read_acm.py` is for a chip that
*is* the USB device (the C3's native USB-Serial-JTAG): the port disappears and
comes back on every reset, so it reopens in a loop instead of dying on the
first drop. A reset pulse on that port (`DTR=False; RTS=True; sleep; RTS=False`)
works through the JTAG unit's emulation, reads as reason `Unknown`, and keeps
`RTC_NOINIT_ATTR` — unlike the WROOM's EN reset.

## `probes/obs-lotb-probe` — Lot B's vehicle, Lot D's ESP8266 MQTT vehicle

A `System` with console, Storage, SystemInfo and — when `secrets.h` defines
`DC_MQTT_BROKER` — MQTT, joined to the LAN from `secrets.h`, the crash
commands compiled in, and a stopwatch around
`System::loop()` printing `LOOPCOST` lines every 5 s (mean and maximum
iteration, and whether the recorder's tick is compiled in). Built with and
without `-DDOMOTICS_FLIGHT_RECORDER_TICK=0` it gives the sampler's cost;
with `-DDOMOTICS_CRASH_HOOKS=0` the callback's removal check. The nodemcuv2
needs it because FullStack never joins a network on an ESP8266 (CI-14);
the WROOM-32D ran FullStack for the death sequence and this probe for the
loop cost. Its components are `symlink://` dependencies, built where they
live: nothing is copied into libdeps, so a component's own `.pio` cannot be
dragged along (the `file://` copy of `DomoticsCore-System` once nested
`examples/FullStack/.pio` recursively, 3.8 GB in ten minutes).

`[env:nodemcuv2-diag]` is OBS-4's ESP8266 diagnostic profile —
`-DDEBUG_ESP_OOM -g` with a fixed build id — the recipe for any example
through `EXTRA_BUILD_FLAGS`. What each flag buys and costs is measured in
the OBS-4 entry of `docs/CODE-ROADMAP.md`; the flags must be `build_flags`
(they have to reach every library). Optionally add `-DDEBUG_ESP_HWDT` for a
stack dump after a hardware watchdog; its greeting prints at the ROM's
74 880 baud, so at 115 200 it is the noise on the first line.

## `mqtt_watch.py`

What a device publishes, as the broker serves it:

```
uv run tools/on-device/mqtt_watch.py 192.168.1.253 --topic 'FullStackDevice/#' \
    --topic 'homeassistant/#' --for 660 --log campaign/wroom/mqtt.log
```

One line per message with the time since start, `R` when the broker served
it retained, the payload size and the payload — the telemetry ticks, the
retained crash record at each connect, the Home Assistant discovery configs.
`--sizes` prints only the configs with their byte counts, the figures the
699-byte EventBus field and the ESP8266's 768-byte MQTT packet are measured
against. `--clear TOPIC` publishes an empty retained message: what a
decommissioned device's `{clientId}/crash` needs. Needs `uv` (paho-mqtt is
declared inline; nothing to install).

## `console_auth_check.py`

The RemoteConsole's auth wait, measured from the outside. Against a build
whose console requires a password (`SystemConfig::consolePassword`; the
probe takes `-DDC_CONSOLE_PASSWORD="…"` in `PLATFORMIO_BUILD_FLAGS`), it
opens Telnet connections and times every `auth` answer: wrong attempts back
to back on one connection (0, 1, 2 s …), a fresh connection from the same
address with the right password (inherits the wait), then another after the
success (no wait). Every attempt is answered; nothing is refused or cut.

```bash
python3 tools/on-device/console_auth_check.py 192.168.1.218 --password probe
```

## `eventbus_race_check.py`

A burst of WebUI settings writes from several connections at once, each of
which publishes to the EventBus from the web server's task while the loop
drains it. The verdict is the device's own uptime, read every second: a
reboot means it died.

```bash
python3 tools/on-device/eventbus_race_check.py http://192.168.1.224 --writes 400 --workers 4
```

**It does not discriminate**: 303 writes against firmware with the race wide
open survived, because a settings write spends its time in flash, not in the
queue. It is a soak of the whole stack — deaths and heap drift under real
requests. What reproduces the race on demand is the probe below. Each write
persists, so it leaves NVS wear behind.

## `probes/eventbus-race`

Core alone, an ESP32, and the two calls that meet: a publisher pinned to core 0
at the async web server's priority, `poll()` on the application core, sixteen
topics so the pending map is a tree rather than one node.

```bash
cd tools/on-device/probes/eventbus-race && pio run -e esp32dev -t upload --upload-port /dev/serial/by-id/...
```

It prints a line a second with what it published, what was dispatched and the
heap. Without the bus lock the WROOM-32D boot-loops before the first line, and
the two backtraces decode to an insert from one task against an erase from the
other; with it, 1.88 million publishes in 89 s and a flat heap. The ESP8266 has
no second task to race against, which is why there is no environment for it.

## `console_watch.py`

Watches a RemoteConsole over telnet, sending commands first when asked, and
counts patterns in the stream so a capture is a figure rather than an impression.

```bash
uv run tools/on-device/console_watch.py <device-ip> --send "core on" --send clear \
    --reset-on "buffer cleared" --count PLATFORM --for 45
```

`--reset-on` exists because the console replays its recent buffer to a new
client: counting from the connection counts history, and two runs then differ by
what was already there. Lines carrying the network name are dropped unless
`--show-ssid` is given, since these captures get quoted in pull requests.

## `probes/core-log-sinks`

Which sink carries which line, one source file per platform. On ESP32 it emits an
ESP-IDF line, an ARDUHAL line and a line from inside a precompiled library, with
`esp_log_set_vprintf` and `ets_install_putc1` installed in turn: the hook sees
only the library's, and the character sink only the core's. On ESP8266 it asks
whether the SDK narrates at all — it does not, until `system_set_os_print(1)`,
because `HardwareSerial::begin()` turned it off.

## `probes/console-ring-cost`

What one line costs in the console's ring, measured with the real `LogEntry`
against the free heap at three line lengths. The figures the ring sizes were
chosen from: 137 bytes on a nodemcuv2 and 152 on a WROOM-32D at eighty
characters.

## `probes/console-platform-lines`

The console leg: an ESP32 that provokes one line of each shape every five
seconds, an ESP8266 that runs a scan every twenty. Read it with
`console_watch.py`. `PLATFORMIO_BUILD_FLAGS='-DPROBE_RELEASE_CAPTURE=1'` is the
red run — it calls `removeCapture()` right after `begin()`, so the state before
the capture existed is reached through public API rather than an edit.

## `probes/ha-codeless-panel`

An alarm panel configured with no code, on the shape a real one carries: two arm
modes and nothing else. Read the retained discovery document off the broker to
see whether it states that no code is required.

```bash
uv run tools/on-device/mqtt_watch.py <broker> --for 20 \
    --topic 'homeassistant/alarm_control_panel/+/+/config'
```

## `ota_trigger_auth_check.py`

What the two OTA trigger routes accept from a client with no credentials.
Enables authentication through `webui_settings`, then reads
`/api/ota/check` and `/api/ota/update` without credentials and with — the
token taken **before** auth was enabled, which is what an observer of one
earlier request has — and restores the previous auth state before it exits.

```bash
python3 tools/on-device/ota_trigger_auth_check.py http://192.168.1.224 --user admin --password secret
```

Two shapes are easy to get wrong and the script fixes them: `/api/ui/action`
reads its parameters from the **query string** while `/api/ota/update` reads
`url`/`force` from the **body**, and the update route only takes its action
branch when a body parameter is present. It prints `/api/ui/token` without
credentials as its own witness, or a run against a device whose auth never
came on reads as a pass. The HTTP codes do not show whether the component
moved: with no downloader wired an accepted trigger ends at
`[OTA] State -> error | No downloader set` on the serial, so read the port
while it runs — that line, not the `200`, is the proof a request got through.

## `webui_auth_check.py`

Which routes an unauthenticated client can read:

```
python3 tools/on-device/webui_auth_check.py http://192.168.1.224 --user admin --password secret
```

Reads `/api/system/info`, the SSE stream and two already-gated siblings
without credentials and with, and prints the codes beside the expected
pair (`401` then `200` with `enableAuth` on; `--auth-off` expects `200` for
both). The stream is read **with** `Accept: text/event-stream`, because
without that header the handler never matches and the server answers 404
whether or not a gate exists — the script prints that reading too, so it
cannot be mistaken for a pass. `--clients` prints the SSE client count from
`/api/system/info`: open the page in a browser first, and `1` means the
stream is up while `0` means `app.js` fell back to polling without a word.
The page itself (`/`) is in the route list: its gate reads the live
configuration since SEC-13, so a runtime `enable_auth` flip is checked
here too.

## `webui_auth_delay_check.py`

How long a wrong WebUI password makes its address wait:

```
python3 tools/on-device/webui_auth_delay_check.py http://device.local --user admin --password secret
```

Enables authentication through `webui_settings`, then times the right
password after one and two wrong ones (refused inside 1 s and 2 s, read
after), checks that a request with no credentials does not count, and sends
a 64-byte upload with the right password inside a wait, which must be
refused `401`. Restores the auth state on exit. A device without the wait
answers `200` on every "inside" row; read the serial port to see that the
refused upload printed no `Upload` line. Each case waits 9 s for the previous
one's wait to lapse, so a run takes about a minute.

## `coredump_check.py`

An ESP32 core dump off the device and decoded:

```
python3 tools/on-device/coredump_check.py http://192.168.1.224 --user admin --password secret \
    --elf .pio/build/esp32dev/firmware.elf --out campaign/wroom --erase
```

Downloads `/api/system/coredump`, compares the bytes received to the
image's own length word, runs `esp-coredump info_corefile` on it against
the ELF and keeps both beside each other; with
`--erase` it mints a token, erases, and reads the route again to see the
404. `--no-auth` and `--no-token` are the negatives (401 on the read, 403 on the
erase — the token is checked first and cannot be minted without
credentials); `--expect-none` is the check after an erase and a clean boot.
`--console HOST` reads `bootdiag`'s `Core dump:` line over the telnet
console before and after the erase, which is the reader the erase route
refreshes. An image received short is reported against its own length word
and never erased, since the device holds the only copy. **Keep the ELF of every build you flash on
a device you cannot walk to**: a dump decodes only against its own.

`esp-coredump` itself comes through `uvx`; the target GDB it drives does
not. The script looks for PlatformIO's `tool-xtensa-esp-elf-gdb` package
(`pio pkg install -g -t platformio/tool-xtensa-esp-elf-gdb`, once) before
the older `toolchain-xtensa-esp32` one, whose GDB links against Python 2.7
and does not start on a current host — the decode then prints the banner
and exits 1 with nothing on stderr. A dump's header carries the app's
SHA-256, and the tool checks it against the ELF: a mismatch is reported,
not decoded.

## `probes/` — the OBS session's board probes

Not tests, not examples: throwaway sketches that produced figures the roadmap
cites — the Priority 11 entries, and later lots. Kept so the measurements can be
repeated. Nothing compiles them: a probe that stops building is found the next
time someone needs it. Each has its own `platformio.ini` with
`symlink://` paths relative to the repository root, so an edited component is
compiled on the next run without clearing `.pio`.

| probe | what it measures |
|---|---|
| `obs-probe/` (`main-esp8266.cpp`, `main-esp32.cpp`, `main-esp32cam.cpp`, each with its `platformio-<target>.ini`; copy the pair to `platformio.ini` + `src/main.cpp` to run one) | the platform alone: what each death leaves for the next boot — abort, OOM in `new`, null dereference, soft/hardware WDT, restart, external reset; RTC survival; core dump presence; the failed-alloc hook. Steps advance through RTC; `START_STEP`/`PROBE_MAGIC` build flags pick where to start |
| `obs-lota-probe/` | a real `System` (Storage + SystemInfo) from the working tree: what the boot diagnostics carry, the old keys removed, the loop watchdog at 5 s abating a hang and silent at 0. Its `boot_heap`/`boot_minheap` key check is inert since Lot B folded those keys into the `bootdiag` blob; the watchdog half still stands |
| `obs-loopmax/` | FullStack with a stopwatch around `System::loop()`: the longest iteration idle and during an HTTP upload (OBS-7 residual 6); `LOOPMAX_WDT=0` disables the watchdog for a discriminating run; the upload it drives is what filed BUG-37 |
| `allocator-shape/` | `HAL::Platform::AllocatorShape` on a board, one constant per series: the EventBus queue is filled without draining and then drained, so the fill measures occupancy and the drain says it was held. The slope across N is the per-event cost, the steps are the deque chunk. It prints and asserts nothing: the Unity suite `DomoticsCore-Core/test/test_eventbus_heap_board` asserts `getQueuedBytes()` against the heap at half and full budget |
| `wifi-scan-ap/` | an async scan started with no configured SSID — the state an operator provisions from, which the native stub cannot speak for. Prints entry count, summary length and heap per second, never the summary itself; two rounds, so a flag that is never released shows as a refused second start. `nodemcuv2` and `esp32dev` |
| `mqtt-link-loss/` | what a device sees when its broker link goes away: one line per `mqtt/connected` and `mqtt/disconnected` as the bus delivers them, with the MQTT state and `HomeAssistant::isReady()` beside them. Restart the broker under it. `-DDC_LINK_LOSS_BROKER=\"…\"` names a broker you can restart — a mosquitto on the bench machine, never a deployment |
| `mqtt-send-stall/` | how long `loop()` and `MQTTComponent::publish()` take against a slow or lossy broker: a burst of `DC_STALL_BURST` publishes of `DC_STALL_PAYLOAD` bytes every 2 s, a `STALL` line every 10 s with the worst of the window, and a `SLOWLOOP`/`SLOWPUBLISH` line for anything over 100 ms. `esp32dev` and `nodemcuv2`. Point `-DDC_STALL_BROKER=\"…\" -DDC_STALL_PORT=…` at a mosquitto in docker with `tc qdisc add dev eth0 root netem delay 150ms 50ms loss 10%` inside it (`--cap-add NET_ADMIN`); read delivery with `mosquitto_sub` on the same broker, one probe at a time on the topic |
| `mqtt-tls/` | an MQTT session over TLS verified against a CA the firmware carries, with NTP for the ESP8266's date check: a `TLS` line every 5 s with the session state and `getLastError()`. `esp32dev` and `nodemcuv2`. The CA comes from `mqtt_tls_ca.h` (`#define DC_TLS_CA_PEM "..."`) in a directory outside the tree, named with `-I` alongside `-DDC_TLS_BROKER=\"…\"`; without it the probe runs TLS with no CA, which must be refused. The broker: `eclipse-mosquitto:2` with a `listener 8883` and `cafile`/`certfile`/`keyfile` from a bench CA; the server certificate needs the broker's address as a `DNS:` subject name, not only `IP:`. Check the negative too: a second CA must be refused |

Credentials for `obs-loopmax`, `mqtt-link-loss`, `mqtt-send-stall` and `mqtt-tls` come from the repository's
untracked `secrets.h`, like the examples. Never paste their output with the
network name in it.
