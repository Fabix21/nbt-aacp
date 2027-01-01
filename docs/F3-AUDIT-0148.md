# 0148 · Can a live F3 channel acquire a wider reservation?

The Intel media player from the vehicle has OE1 descriptors for two source numbers.
Both reference ARM images only register key 1 with width 4 for OE1. HDD1 also
registers key 2 with width 12. See [the resource table](F3-AUDIT-0145.md) and
[the mapping getter](F3-AUDIT-0147.md). Width values are raw resource units.

## Active channel

I checked the following two paths in the 2014 ARM AudioProcess and compared
the branches with the 2013 reference. All addresses below are virtual.

| Operation | 2014 | 2013 | Observed behavior |
|---|---|---|---|
| SetChannel on an occupied channel | 0x1ACC30 | 0x1AB774 | Tests the state and compares incoming source settings |
| Equal settings | 0x1ACC6C | 0x1AB7B0 | Updates logical source only, returns success |
| Changed settings | 0x1ACD00 | 0x1AB844 | Logs “not UNUSED and SettingsChanged”, returns zero |
| RequestResource | 0x1AC0E4 | 0x1AAC28 | Checks the flag at channel offset 0x44 |
| Reuse | 0x1AC124 | 0x1AAC68 | Returns without creating a job |
| New connection | 0x1AC134 | 0x1AAC78 | Submits source and sink records for a new job |

The 2014 comparator at 0x1A77B8 checks the record type and the byte at +0x0C
before comparing a numeric ID or a string. The byte becomes part of the
endpoint record in 0x3680B8. For an unused channel the path at 0x1ACC88
calls 0x1AB55C to update the source, then copies the sink. Only the new
connection branch above calls 0x3682B0. The instruction sequences starting
at SetChannel (56 words) and RequestResource (29 words) match in the two
images after excluding direct BL target displacements.

A mapping update can enter the priority list via 0x1BB20C and 0x1BB170.
That does not establish that the current resource was replaced. Sending
the same EQ layout again leaves the channel identity unchanged. Changing
the selector on the occupied path would encounter the changed-settings
check. No remap or forced disconnect has been added.

## Remaining test

Run the read-only [mapping reader](../scripts/source-map/README.md) with F3
already selected and compare the two returned selectors. A selector of 1 for
OE1 and 2 for HDD1 would agree with the reference. If the car registers a
wider OE1 resource, the next candidate is the initial F3 allocation before
the channel is occupied. A release and rebuild could interrupt playback
even if the logical source stays F3. The mapping alone cannot establish
that this resource exists. A live allocation trace or the matching ARM
image is needed. The test build makes no new MOST requests.

## 00FC levels

The buffered speech handler ignored the negative idle value. In QNX the
recognition → -1 replay failed before the fix. The real-time handler already
cleared the voice flag. The buffered mixer now follows that same rule.
The 00FC mixer halves alternate-stream prompts outside speech and calls.
Silent alternate samples stop ducking music after a 100 ms hold and the
existing release ramp. Positive gain uses one peak limit across all six
music slots. The default stays at unity. Existing audio gain below unity
also scales prompts. The secondary radio output is unchanged.

Statistics adds mediaPeak and navPeak before gain in 1 s windows. gainQ12
is the selected gain (4096 means unity), duckPct is the current music
envelope in percent and speech is the speech flag. Peak values are PCM
magnitudes, not integrated loudness. See [test steps](TEST-0148-PL.md).
