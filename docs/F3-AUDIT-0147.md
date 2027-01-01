# F3 route audit and C2A diagnostics · 0147

## What the vehicle HMI selects

In the F32 Intel HmiMain3D image (SHA-256
`554b67d4d6317cfb1715d544874fae8ddd2c975be503c9e2514e2dc2f3a0d693`)
the forward lookup at 0x0899C080 checks 136 records of 20 bytes from
0x09879224. The source key is the first word. The next three words
are connection IDs indexed by the sink context at +0x28.

| Default path | HMI key | First connection | ARM reference ESource |
|---|---|---|---|
| Music Collection 1 | 23 | 00EA | 3B |
| Music Collection 1, multichannel | 24 | 00FC | 6C |
| Online Entertainment Download 1 | 29 | 00F3 | 88 |
| Online Entertainment Streaming 1 | 2C | 01D0 | separate stream |

All table keys above are hexadecimal. Music Collection case 1 branches at
0x090A23F4 to the test of feature 0x902 at 0x090A2478. The branch at
0x090A2486 selects 23 or 24. The two identical feature dictionaries
in this image label 0x902 as active MULTICHANNEL. The nearby HMI log at
0x0899DF86 tests the same feature. ENT_MULTICHANNEL has a different
index (0x48). Online Entertainment Download case 1 branches at
0x090BBBCF directly to 0x090BBC3E and returns 29. The Streaming
counterpart branches at 0x090BC11B to the 2C path. No second choice
for the first OE device was found in these default selectors. This does
not rule out other functions or firmware versions. No coding changes.

## What the ARM getter can establish

The reference AudioProcess base getter at 0x36468C returns an empty result.
The implementation next to the registration function in the audio manager
vtable at 0x46BB48 overrides it (slot +0x10, target 0x1A9514). It walks
443 triples via 0x17836C at 0x43B79C and reads the first matching internal
source record via 0x362B54. Registration at 0x1AA8FC walks all matches.
For key 88, the first is internal 80 with sink 1 (speakers), followed by
D0, 112 and 17C for other sinks. Key 6C first maps to internal 77 for
speakers and also has 1AD for a dummy sink. A mapping write could therefore
affect more than one context. The standalone reader only asks for the
mapping. It cannot establish current bandwidth or change an allocation.

In this reference the resource query handler at 0x39E948 returns an empty
container. The update at 0x39E3F0 only logs. The presence of DSI table
serializers does not prove that the server populates them. Avoid inferring
an empty route from these queries.

## 0147 change

Previously a locally rejected Get left a window in which an unrelated BMW
status could authorize a report. A failing host replay reproduced this.
Only a queued Get now opens the matching window. The existing limit of two
attempts remains. Validation applies to layout 0D as well as stereo.
An observed F3 SrcNr 2 is visible but never used for a new outgoing report.
No new MOST endpoints, source numbers, coding or automatic USB/DVD behavior.

Statistics JSON adds optional fields to schema 1. bmwKind 0 means no current
match, 1 means reset, 2 means active template, 3 means unknown. bmwSrc,
bmwLayout and bmwAgeMs refer to the matched status. bmwToAmp distinguishes
a player message directed at the amp from one to our client. A newer player
update invalidates the displayed match. txSrc describes a locally queued
5.1 report. nativeCC is retained for compatibility. It is not authoritative.
A time match cannot prove causality. BMW may return a cached property.

Run `python scripts/inspect_surround.py capture.json` for the Ls check and
distinct observations. The same file from 0145 or 0146 still works, with no
inferred BMW or TX fields. See [in-car steps](TEST-0147-PL.md).

Host replays cover a rejected Get with a subsequent unsolicited status,
a successful retry, source changes, reset, invalid native templates,
monitor routing and five simulated 00FC gaps. QNX replay passed 6/6 F3
isolated channels and 12/12 A/B impulses, with identical discrete samples
on F3 slots 2–7 and 00FC. Physical output still requires the car.
