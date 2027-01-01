# F3 wide init · CP103 0149

This local build merges valinet/nbt-aacp v2027.01.01.227-ad47da27 and
the CP103 branch through 0148. It adds a separate opt-in Sound setting.
The normal F3, F3 slot isolation and 00FC modes do not initiate mapping
requests. The USB and DVD profiles have no new C2A behavior.

## Hypothesis

The Intel player in the test vehicle describes AuxInOE1 selector 2 as a
multichannel source with a width field of 12. The two older ARM profiles
only enumerate key 1, width 4. A mapping can be accepted by the audio
manager and still fail at resource allocation. See [the prior audit](F3-AUDIT-0148.md).
A successful F3 experiment would require an actual OE1 multichannel resource
on the vehicle. Neither a setter return value nor the phone format proves this.

The 2014 ARM reference has requestRegisterSourceMapping at request ID 0
(0x228464 and 0x3EB944) and requestGetSourceMapping at ID 6 (0x228494).
The register handler at 0x367050 receives the source plus a tagged resource.
The response at 0x3EB498 contains the same logical fields. Reusing the
returned representation for the request is a hypothesis pending a car trace.

## Sequence

1. A normal CarPlay music request for F3 opens input_multich_0. Only wide
   mode defers the output-ready marker through two successful writes with
   layout 0xb0c00800 and successful A2I Start. The stock three-second
   fallback can issue a normal start without a mapping change.
2. Require an observed C03 with no F3 entry, a live music session and no
   call or prompt. Use a dedicated DSI connection. Read both configured
   mappings. Expect ESource 0x88 = AuxInOE1/1 and 0x6C = AuxInHDD1/2.
   Abort the experiment on incompatible or missing replies. The mapping
   window is 800 ms. The existing source selection remains in control.
3. Replay only the OE1 mapping with the selector byte changed to 2 and
   request a readback. After 100 ms the normal main loop may issue its
   existing 053 for 00F3. There is no request for 00FC, disconnect, forced
   retry or new MOST source. The manager might reject the selected resource.
4. Send back the original OE1 bytes and request a second readback when
   C03 confirms F3, the request fails or is cancelled, or the temporary
   window expires (nominally 1.5 s). This is best effort. A process kill
   or lost DSI connection could prevent restoration. Both readbacks are
   processed after the dedicated callback returns. The start is timed,
   not gated by readback. Check the returned selectors independently.
5. The ordinary APAC detector still gates C2A. Only wide mode can follow
   SrcNr 2 from a matched active BMW OE1 template. A reset cannot authorize
   SrcNr 2. A validated active 5.1 template needs no outgoing status.

The probe changes a runtime source mapping, which can affect multiple
contexts. Do not infer the result from elapsed time or a successful send.
Check the rear-only file and all six speaker positions on a parked vehicle.
See [Polish test steps](TEST-0149-PL.md).
