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
