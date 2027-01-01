# 0146 · CarPlay source selection and native route audit

## 00FC pause

An earlier 0142 capture contains the sequence below. There is no matching
capture from the reported drive on probable 0144. The recurrence interval
is a listening estimate. The two-minute USB startup retry is scoped to
other sources.

| Time in capture (s) | Observation |
|---|---|
| 355.890–355.892 | Empty C03 source table, FC → FF, AUX_LEFT_PAUSE key 85 |
| 355.893–355.917 | CarPlay handles pause, closes output and receives rate zero |
| 364.632–365.291 | Playback resumes while empty, 053 requests FC, C03 confirms FC |

FF here is the log representation for no main source. A genuine switch
to radio in the same capture also passed through empty for 685 ms.
An empty table by itself cannot distinguish the two cases.

With the default source controls, 0146 defers the pause on an exact empty
table from 100E after at least five seconds of sole, active 00FC playback.
After 1.6 seconds without a replacement it asks for the output and allows
one normal 053 request once the output is ready. C03 remains authoritative.
The total window is 4.5 seconds. A real switch or timeout can send an
explicit CarPlay pause if music is still playing. The recovery path never
presses Play. A deliberate selection of no source could trigger the same
single retry. A brief interruption of the output is still possible.

Host tests exercise the production knob callback with a fake MOST client,
including five simulated gaps spaced 120 seconds apart, a manual pause,
a phone call and a switch to radio. The interval is test input. The tests
cannot establish why the car stopped or guarantee another C03 response.
QNX audio replay, the six-channel WAV, installer guards and the extracted
45-entry payload passed verification. See [listening steps](TEST-0146-PL.md).

## F3 · two different layers

The Intel media application from the test vehicle describes both HDD1
(24/40) and OE1 (24/50) with the following enabled entries. The second
part of each address is the instance. SourceType is a separate field.

| SrcNr | SourceType | Resource width value | AudioType at new reservation | Input list |
|---|---|---|---|---|
| 1 | 0 | 4 | 1 | stereo |
| 2 | 2 | 12 | 2 | multichannel |

The requested source number selects an entry. An independent
forceMultiChannel flag reflects availability of an enabled type 2.
In the new reservation path examined, the queue selects the input list
using AudioType. An already allocated audio ID may be reused. Logging
the flag alone cannot establish the selected device.

The [ARM references](F3-AUDIT-0145.md) only register the first OE1
resource in the versions examined. Their hardware and firmware may differ
from the test vehicle. Two Intel entries establish support at the descriptor
layer only. No captured F3 allocation identifies the actual SrcNr, device
or matching ARM resource yet. No additional resource request is sent by
0146. USB and DVD behavior stays unchanged.

For a fresh F3 allocation, correlate SrcNr, AudioType and Device with
the isolated monitor test. If the stereo pair is the only audible signal,
check which resources the installed ARM side registers before considering
a different native route. If front output survives muting slots 0–1,
investigate downstream mixing. A discrete rear signal still needs a check
of the remaining five channels.

## What the first C2A byte can establish

The Intel player filters its source table to ALLOCATED entries. For an
active EQ update it prefers a type 2 or 4 entry and otherwise uses the
last allocated entry. With none, the helper returns zero. The separate
reset path sets zero and unknown sampling frequency. A stored property
can lag a routing change. This narrows the source selection at the time
of the update but cannot establish a live device or an ARM allocation.

For the earlier 0142 control, all 14 BMW responses identified SrcNr 2.
Two carried layout 0D. Twelve carried layout 02 and were followed by a
local 0D report. The same source can describe two different program
layouts. In 0144, the F3 "5.1 report queued" state on the screenshot
requires an earlier accepted template with SrcNr 1 or a reset template
with SrcNr 0. That UI cannot distinguish them. Its outgoing 1 was chosen
by the application, so it is insufficient to infer the incoming number.

Run `python scripts/inspect_surround.py logs.zip recording.json` with
Python 3.9+ on the installer ZIP, knob.log, an ENET capture, or separate
Statistics JSON files. No car connection is required. Each file is
independent. Inputs retain their command-line order. BMW entries require
a matching active source, known endpoints, a queued Get and a recognized
player status within a second. TX rows are local sends. A missing row
may mean a truncated log or a different template. Keep the originals.

The Ls check looks for three or more consecutive APAC samples spanning
at least one second with increasing block counters, stable error counts,
only Ls above silence and matching monitor levels. It checks the sampled
windows, not the time between them. The 60-second Ls control is appropriate.
An output of "No continuous Ls control" leaves the result inconclusive.

## Reading the configured source on the car

The 2014 ARM AudioProcess reference resolves a connection through the
216-entry CM table at 0x514AA4 (lookup at 0x2243B8). All three entries
below point to the same sink descriptor at 0x4A79B4.

| Connection | Entry | Source descriptor | ESource | DSI resource | Selector |
|---|---|---|---|---|---|
| 00F3 | 5152FC | 4A8128 | 88 | AuxInOE1 | 1 |
| 00FC | 5153A4 | 4A79FC | 6C | AuxInHDD1 | 2 |
| 00EA | 515224 | 4A6AA8 | 3B | AuxInHDD1 | 1 |

Addresses and IDs are hexadecimal. At 0x213AAC the selected descriptor
supplies the source key, name and selector. The plugin constructor at
0x223830 retains them. Registration via 0x222C18 and 0x229CA4 uses a
tag-2 resource. At 0x156AF4 the routing job checks the bandwidth of an
existing connection. The allocation path at 0x157900 checks the width
of a free socket. Changing the reported program layout alone provides
no evidence that the underlying reservation changed.

The [standalone reader](../scripts/source-map/README.md) subscribes only
to 0x80000000 on DMMAudioManagement 1.0 and requests mapping 6 with
a four-byte ESource (0x2283A0, 0x16D88C, 0x16D750). Handler 0x366588
reads the configured resource. The response at 0x3EB498 has type 0x200.
The writer chain 0x16C9F8 → 0x170C70 → 0x170C14 emits the key and tag.
Tag 1 carries three bytes. Tag 2 uses 0x170EFC to write a counted string
and a selector byte. Padding and event delivery still need checking on
the vehicle. No setter or focus request is part of this test.

The keys above are a hypothesis for the owner's firmware. Verify the
00FC control first. Neither a matching response nor a queued C2A proves
what the amplifier received. A timeout does not establish stereo.
