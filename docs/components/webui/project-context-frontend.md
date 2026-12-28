<!-- workline
sources: [DomoticsCore-WebUI/webui_src/index.html, DomoticsCore-WebUI/webui_src/style.css, DomoticsCore-WebUI/webui_src/app.js, DomoticsCore-WebUI/webui_test/harness.js, DomoticsCore-WebUI/webui_test/app.test.js, DomoticsCore-WebUI/webui_test/package.json]
checked: 3c4d96c
verified: agent:documentalist
-->
# DomoticsCore-WebUI -- Front End

Part of the [DomoticsCore-WebUI Project Context](project-context.md) (AI reference).

## Frontend Source (`webui_src/`)

| File | Lines | Purpose |
|------|-------|---------|
| `index.html` | 171 | Dashboard HTML shell |
| `style.css` | 527 | Responsive theme-aware styles (dark/light/auto) |
| `app.js` | 1349 | Frontend logic: schema fetch, SSE/polling, dynamic rendering, actions |

## Front-end Suite

The front-end suite runs `webui_src/app.js` in jsdom, the one npm dependency, pinned by `package-lock.json`: `cd webui_test && npm ci && npm test`. Its harness replaces the app's `init()` and removes the page's `DOMContentLoaded` bootstrap, so nothing polls; a test builds the cards it needs and drives them, and an exception inside a handler fails the case. It proves what the page draws and sends, not how a browser lays it out, and it does not run the custom JavaScript a component injects.

A rendered settings field shows the schema's placeholder, not the stored value, until the first SSE tick redraws it — roughly five seconds after load. Anything that drives the page must wait for the field to carry the stored value before editing it: setting a field to the value the device already holds fires no `change` event, so `applySave()` posts nothing and the run looks like a clean negative while measuring nothing.

A tick that gets no update (no answer, a status that is not `ok`, or a failed schema request) counts as missed; three in a row (6 s) write `Device unreachable — retrying…` into `#connectionBanner`, a `role="status"` live region under the header, and set `body.unreachable`, which dims `.main-content` and sets `--banner-height`, by which `.content-wrapper` and `.sidebar` move down so the banner covers neither (`embed_webui.py` keeps the spaces around `+` in the CSS, which that `calc()` needs; the suite checks the page as the firmware serves it, through `webui_test/embedded_page.py`, which needs `python3`). An unplugged device refuses nothing, its request just hangs: one request is in flight at most (`this.request`), and each tick (`pollTick()`) counts its miss if no answer came within 1 s of it. A busy device may answer later than the tick: its request is kept through the next ticks, each counting its own miss, and the answer that comes is drawn and clears the count; only a request older than 3 ticks (6 s), or 10 ticks (20 s) for the schema, is aborted and asked anew. So the banner shows about 6 s after the cut, unplugged as refused: 7 s at most while the page polls, 9 s when the stream had just spoken. The first update that arrives, polled or streamed, puts the count to 0 and clears both. The count lives in the tick, so a save that stops polling counts nothing, and `stopPolling()` drops the request in flight uncounted; an SSE `error` closes the stream and sets `sseSource` to null, so the tick polls again and reopens the stream from the next `_sse` hint. A page holds one stream at most: `connectSSE()` opens none while one is open (`sseSource`) or still opening (`sseOpening`). An unplugged device breaks no connection, so while the stream is open a tick with no stream message in the last 2 s counts a miss, and the tick that would be the third polls `/api/ui/updates` instead (the stream sends every `wsUpdateInterval`, 5 s by default, possibly longer): an answer clears the count, and after the banner it also drops the silent stream, open or opening, and takes a new one from `_sse`. The suite's harness stands in a fake `EventSource`, a route reply that is a promise (`hang()`, one that never settles) for a device that does not answer, honours a request's abort `signal`, and, with `heldTicks`, lets a test run the tick one at a time (`env.tick()`).

A refused field is drawn refused: the answer's `"error"` reason is written under the field the value was typed into, or on the card when no field is in cause. A card declared `saveTogether` sends its whole Save in one request (field `save`, a JSON object of the changed fields); a refusal of it takes nothing, its reason goes under the field the answer names (`"field"`), and a tick it held is drawn back. It is cleared when the next attempt starts, on entering edit mode and on cancel — never on a redraw, which happens every tick and would wipe it. A refusal that names nothing shows nothing: the field still reverts from the stored value at the next tick, and outside edit mode (`alwaysInteractive`, and every dashboard card) only once focus leaves it, since `updateCardData` skips the input holding focus.
