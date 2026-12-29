NBT - stereo / 5.1 switching diagnostics over ENET

1. Park the vehicle, connect the laptop via ENET and switch on iDrive.
   Prepare 2.0 and 5.1 files in the BMW player, on USB or Music Collection.
   Select the stereo file.
2. Run START.bat. The default SSH address is root@169.254.199.99, port 22.
   If prompted, confirm the host key and enter the password locally.
3. When START TEST appears, switch 2.0 -> 5.1 -> 2.0 in the BMW player.
   Repeat if desired. The trace runs for 60 seconds.
4. The tool then collects the full, unfiltered sloginfo system log. Wait for
   completion and send the file from Desktop\NBT-Trace-51 for analysis.
   Review it before sharing: it may contain track names, phone information
   or other personal data. The log is not anonymized.

Requires Windows with the OpenSSH client and working SSH access to the NBT.
The tool runs the installed nbt_knob in --trace mode with a separate FIFO;
it does not install files on the vehicle. MOST and system logs are saved
directly on the laptop. If capture is incomplete, share the file and error.
