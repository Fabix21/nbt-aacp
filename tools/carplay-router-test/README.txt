CarPlay router comparison over ENET (Windows)

Park, connect ENET and switch on iDrive. Run START.bat. For each phase,
disconnect CarPlay, select and play the indicated 2.0 or 5.1 file in BMW's
native player and press Enter. Enter the SSH password if prompted. Only after
CONNECT NOW appears, connect CarPlay and play audio immediately. The tool
captures the full system slog after 30 seconds, separately for each phase.
Keep the car on and the session connected during capture.

Send both files from Desktop\NBT-Router-Test for analysis. Full slog files
are not anonymized and may include personal data: review before sharing.
The system log can roll over quickly. Router lines may not identify their
client: this test cannot guarantee attribution of CC to CarPlay. If the
needed lines are missing or ambiguous, more instrumentation may be necessary.
Requires Windows OpenSSH, SSH access to the head unit, and ENET. This tool
has not yet been tested on the vehicle.
