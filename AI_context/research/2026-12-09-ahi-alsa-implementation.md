# Initial AHI ALSA capture and duplex implementation

The AROS fork branch ahi-alsa-capture starts at
cf305037adbc34dbe47cc1777f2a560eda58232d. It has three reviewable commits:

| Commit | Scope | Executed qualification |
| --- | --- | --- |
| f195cd598a | Nonblocking ALSA input, negotiated parameters, reads in frames, retry and recovery classification | With libasound and the WSLg Pulse route, stereo S16 at 44.1 kHz negotiated a 320-frame period and a 1,920-frame buffer. The host received 44,100 frames, including 98 partial reads and 182 retries. A function-table injection exercised EAGAIN, EINTR, EPIPE, ESTRPIPE, failed prepare and removal. |
| ff4739a23f | AHI capture-only worker, alternating 20 ms buffers and a dedicated exit acknowledgement | Two start/stop cycles retrieved real WSLg input through AHI hooks. The final run delivered 43 and 88 complete blocks, with zero invalid blocks or callbacks after stop. Unit 0 CMD_READ completed 17,640 bytes with signal. A missing ALSA input returned an AHI error in both cycles and the same guest still played the full test signal. |
| 7dd685642a | Experimental same-control duplex and independent direction transitions | Playback-first, capture-first and combined start passed on WSLg. In the capture-first run recording continued for 25 more blocks after playback stopped. Stopping capture in the other two runs left its callback count unchanged. Pulse exposed simultaneous streams in 22 polling snapshots and the sink monitor registered a 660 Hz tone in both channels. |

The capture worker uses nonblocking host reads, waits a guest tick when
idle and limits repeated suspended recovery. On a discontinuity it
discards an incomplete block. Stop sets the exit condition and waits
for the worker to close the handle before freeing the buffers. The
capture prototype still uses the mix rate chosen by existing playback
allocation. A playback-absent configuration, a wider frequency matrix
and native hardware routes still need qualification.

The rebuilt bridge and driver were compiled with host GCC and the
matched AROS GCC 10.5.0 SDK as appropriate, relinked with baseline driver
objects and installed only in the writable guest. The guest driver was
restored after each experiment. The fresh top-level build initially
stopped while fetching Unicode build data because of sandbox DNS.
Results are from the targeted relink, not a fresh image build.

The 440 Hz playback regression after bridge and driver changes matched
the earlier sink amplitude to the reported precision on both channels.
Duplex recovery under real XRUN, hot unplug, abort of a pending read,
latency, long-run drift and regressions on other host routes remain
open. The recovery injections exercise bridge control flow only.
The experiment does not enable AHI capability advertisement. Both
attributes remain false, so normal unit-level simultaneous I/O remains
gated. The duplex probe uses low-level control tags on one audio control.
The existing playback wait and playback-only behavior were preserved.

Run tests/voice/ahi_capture.c with the matched SDK and -lm. With no
arguments it exercises capture callbacks and start/stop. Pass --device
for a bounded unit-0 read and --duplex for the three low-level duplex
transitions. Keep the guest launch externally bounded and monitor the
PulseAudio sink as described in the [baseline](2026-12-09-ahi-alsa-capture.md).
The fork contains the source changes and no pull request was opened.
[Logs](evidence/ahi-alsa-implementation/)
