# WSLg audio and AROS hosted AHI

WSL2 exposes PulseAudio at `unix:/mnt/wslg/PulseServer`, with
`RDPSource` and `RDPSink` as defaults. The host initially lacked the
ALSA PulseAudio plugin and control utilities. With libasound2-plugins
1.2.7.1-1ubuntu5, alsa-utils and pulseaudio-utils installed, ALSA
listed `pulse`. The original ALSA default still targeted card 0 and
failed because this WSL distribution has no /dev/snd card.

Set `ALSA_CONFIG_PATH` to the absolute path of the
[experiment config](evidence/voice-wslg/asound.conf) for each process.
It overrides both `pcm.default` and `ctl.default` without changing
global or home configuration. In Linux, arecord and aplay succeeded
separately and concurrently with this default. PulseAudio showed an
active source-output on RDPSource and sink-input on RDPSink at the same
time. Mono capture delivered 44,100 frames in the standalone run and
176,400 frames in the duplex run, with nonzero signal in both. This
verifies stream transport. Acoustic latency, fidelity and echo are
outside this control. The sandbox blocked direct socket access, so
the controls used the authorized host execution path.
[Linux evidence](evidence/voice-wslg/host.log)

In the same environment, the matched AROS hosted image no longer
reported the card-0 ALSA mixer error. Its read-only AHI probe still
reported one mode, 00420002, with record=0 and duplex=0. The probe
queries attributes without starting guest playback or capture.
[Boot](evidence/voice-wslg/aros-boot.log) ·
[AHI probe](evidence/voice-wslg/ahi-caps-wslg.log)

The pinned AROS tree at cf305037adbc34dbe47cc1777f2a560eda58232d
establishes the remaining driver limit. The ALSA bridge opens
`default` only as `SND_PCM_STREAM_PLAYBACK` and binds PCM writes.
The AHI start callback returns AHIE_UNKNOWN for AHISF_RECORD,
AHIDB_Record explicitly returns FALSE, and AHIDB_FullDuplex falls
back to FALSE through modeinfo.c. No AROS source was changed.
[Driver audit](evidence/voice-wslg/aros-driver.log)

Keep host ALSA/PulseAudio capture and native replay as separate
bench controls. The current ALSA AHI mode cannot qualify live guest
capture or duplex. Captured audio stays local under the ignored
.voice-work directory. The contention investigation is paused at
the owner's direction.
