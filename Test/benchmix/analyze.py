#!/usr/bin/env python3
"""Check benchmix PCM against an independent integer mixer; summarize raw timing.

Usage: python3 analyze.py RUN_DIRECTORY [RUN_DIRECTORY ...]
Each directory contains measure.log, benchmix7.pcm and benchmix8.pcm.
The fixture is four looping mono8 voices at 8000/11025/16000/20000 Hz,
volume 1/8, pans 0,1/4,3/4,1. Paula modes 0x20007/8 produce stereo16.
The expected phase uses the mixer's 16-bit fractional step, with no interpolation.
This checks the captured mixer output, not the later Paula DAC conversion.
"""

import hashlib
from pathlib import Path
import struct
import sys

WAVE = (0, 24, 45, 59, 64, 59, 45, 24, 0, -24, -45, -59, -64, -59, -45, -24)
VOICES = ((8000, 8, 0), (11025, 6, 2), (16000, 2, 6), (20000, 0, 8))


def check_run(directory):
    cases = []
    profiles = []
    lines = (directory / "measure.log").read_text().splitlines()
    if "PASS probe" not in lines:
        raise ValueError(f"{directory}: incomplete guest run")
    for line in lines:
        if line.startswith("CASE "):
            cases.append([int(field, 16) for field in line.split()[1:]])
        elif line.startswith("PROF "):
            profiles.append([int(field, 16) for field in line.split()[1:]])
    if (len(cases) != 2 or len(profiles) != 2
            or any(len(case) != 10 for case in cases)
            or any(len(profile) != 20 for profile in profiles)):
        raise ValueError(f"{directory}: expected two complete CASE/PROF records")
    if {case[0] for case in cases} != {0x20007, 0x20008}:
        raise ValueError(f"{directory}: expected one normal and one fast case")
    for case, profile in zip(cases, profiles):
        mode, voices, rate = case[:3]
        if mode not in (0x20007, 0x20008) or voices != 4:
            raise ValueError(f"{directory}: unexpected workload")
        # CONVERT_PRE in Paula can repeat mixing to fill its minimum buffer.
        # Initial filling can therefore add mixer/output calls, not PreTimers.
        # Count actual skip returns: a pre/mix tolerance would hide skips.
        if any(value <= 0 for value in case[2:10] + profile[:10]):
            raise ValueError(f"{directory}: missing or zero workload/timing counters")
        if profile[19] != 0:
            raise ValueError(f"{directory}: PreTimer skipped {profile[19]} calls")
        calls = profile[1]
        if calls < profile[0]:
            raise ValueError(f"{directory}: fewer mixer calls than PreTimer calls")
        if case[5] != calls:
            raise ValueError(f"{directory}: output count does not match mixer count")
        if case[6] != case[5]:
            raise ValueError(f"{directory}: silent output buffers")
        data = (directory / f"benchmix{mode & 15}.pcm").read_bytes()
        if len(data) != 8192 or profile[5:8] != [8192, 3, 440]:
            raise ValueError(f"{directory}: incomplete or unexpected PCM format")
        steps = [(frequency << 16) // rate for frequency, _, _ in VOICES]
        for frame, actual in enumerate(struct.iter_unpack(">hh", data)):
            samples = [WAVE[((frame * step) >> 16) % len(WAVE)] for step in steps]
            expected = tuple(sum(sample * voice[channel + 1]
                                 for sample, voice in zip(samples, VOICES))
                             for channel in (0, 1))
            if actual != expected:
                raise ValueError(f"{directory}: mode {mode:x}, frame {frame}: "
                                 f"{actual} != {expected}")
        hz = case[7]
        print(f"{directory} mode={mode:x} flags={profile[10]:x} "
              f"rate={rate} calls={calls} pre={profile[0]} skips={profile[19]} "
              f"output={case[5]} nonzero={case[6]} "
              f"pcm_sha256={hashlib.sha256(data).hexdigest()}")
        print(f"  ticks/buffer: pre/post={profile[2] / profile[0]:.2f} "
              f"mixer={profile[3] / calls:.2f} callback={profile[4] / calls:.2f}; "
              f"EClock={hz} Hz, timer-pair={profile[8] / profile[9]:.2f} ticks")
        if len(profile) >= 19 and profile[11]:
            print("  scratch stages ticks/buffer: " + " ".join(
                f"{name}={value / profile[11]:.2f}"
                for name, value in zip(("Mix", "master", "output", "channelinfo"),
                                       profile[12:16])))
            print(f"  selected={profile[16]:08x} AddLofiByteStereo={profile[17]:08x} "
                  f"mastervolume={profile[18]:08x}")


if __name__ == "__main__":
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    for argument in sys.argv[1:]:
        check_run(Path(argument))
