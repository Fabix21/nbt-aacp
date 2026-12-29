CarPlay router comparison over ENET (Windows)

Park, connect ENET and switch on iDrive. Run START.bat. For each phase,
disconnect CarPlay, select and play the indicated 2.0 or 5.1 file in BMW's
native player, then connect CarPlay and play audio for a few seconds. Press
Enter immediately. Enter the SSH password if prompted. The program captures
the full system slog separately for each phase, without changing settings.

Send both files from Desktop\NBT-Router-Test for analysis. Full slog files
are not anonymized and may include personal data: review before sharing.
The system log can roll over quickly; SSH authentication can add delay.
If the needed router lines are missing, another capture may be necessary.
Requires Windows OpenSSH, SSH access to the head unit, and ENET. This tool
has not yet been tested on the vehicle.
