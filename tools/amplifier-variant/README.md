# Read AMPLIFIER_VARIANT via ENET

Run `python read_amplifier.py` on a Windows laptop connected by ENET with
the ignition and iDrive on. The tool discovers the link-local BMW gateway,
requests only HU_NBT UDS ReadDataByIdentifier `0x3002`, and prints
`AMPLIFIER_VARIANT`. It makes no coding changes and does not request a reset.
It does not require SSH.

The field mapping is from the tested F32 `HmiMain3D` NBT_L15184A coding
table: offset `0x1d`, mask `0xc0`, values `0=internal`, `1=external`,
`2=most`. The tool rejects missing or suspicious data and unknown variants.
The mapping requires verification on other HU_NBT software versions.

On success a short result is saved in `~/NBT-Logi` without the VIN or raw
coding block. `python test_read_amplifier.py` runs offline mocked protocol
and decoding checks; it does not connect to a vehicle.
