#!/usr/bin/env python3
"""
Generate a retro chiptune WAV audio track for Sharp Zaurus SL-C860.
Format: 16-bit signed linear PCM, 44100 Hz, Stereo.
"""

import math
import struct
import wave
import sys
from pathlib import Path


def generate_chiptune_wav(output_path: str, duration_sec: float = 6.0):
    sample_rate = 44100
    total_samples = int(sample_rate * duration_sec)
    
    # Musical notes (frequencies in Hz)
    # Pentatonic / C-minor retro arcade arpeggios
    notes = [
        261.63, 311.13, 392.00, 466.16, 523.25,  # C4, Eb4, G4, Bb4, C5
        587.33, 622.25, 783.99, 932.33, 1046.50  # D5, Eb5, G5, Bb5, C6
    ]
    
    # Pattern of 16th notes (each note ~125ms = 8 notes/sec)
    note_duration = 0.125
    samples_per_note = int(sample_rate * note_duration)
    
    melody_idx = [
        0, 2, 4, 7,  4, 2, 7, 9,
        0, 3, 4, 8,  4, 3, 8, 9,
        1, 4, 5, 8,  5, 4, 8, 9,
        0, 4, 7, 9,  7, 4, 2, 0
    ]
    
    frames = bytearray()
    
    phase_lead = 0.0
    phase_bass = 0.0
    
    for i in range(total_samples):
        t = i / sample_rate
        note_step = int(t / note_duration) % len(melody_idx)
        freq_lead = notes[melody_idx[note_step] % len(notes)]
        freq_bass = notes[melody_idx[note_step] % len(notes)] * 0.5
        
        # Lead: Square wave with 25% duty cycle
        phase_lead += (2.0 * math.pi * freq_lead) / sample_rate
        duty = 0.5 if (int(t * 8) % 2 == 0) else 0.25
        lead_val = 6000.0 if ((phase_lead % (2.0 * math.pi)) < (2.0 * math.pi * duty)) else -6000.0
        
        # Bass: Triangle wave
        phase_bass += (2.0 * math.pi * freq_bass) / sample_rate
        bass_phase_norm = (phase_bass % (2.0 * math.pi)) / (2.0 * math.pi)
        bass_val = (4.0 * abs(bass_phase_norm - 0.5) - 1.0) * 8000.0
        
        # Subtle decay envelope per note
        sub_t = (i % samples_per_note) / samples_per_note
        env = max(0.1, 1.0 - (sub_t * 0.6))
        
        # Mix
        left = int((lead_val * 0.7 * env) + (bass_val * 0.6))
        right = int((lead_val * 0.9 * env) + (bass_val * 0.5))
        
        # Clamp to 16-bit range
        left = max(-32767, min(32767, left))
        right = max(-32767, min(32767, right))
        
        frames.extend(struct.pack("<hh", left, right))
        
    out = Path(output_path)
    out.parent.mkdir(parents=True, exist_ok=True)
    
    with wave.open(str(out), "wb") as wf:
        wf.setnchannels(2)      # Stereo
        wf.setsampwidth(2)      # 16-bit
        wf.setframerate(sample_rate)
        wf.writeframes(frames)
        
    print(f"Generated retro chiptune audio: {output_path} ({out.stat().st_size / 1024:.1f} KB, {duration_sec}s)")


if __name__ == "__main__":
    out_file = sys.argv[1] if len(sys.argv) > 1 else "/tmp/retro_test.wav"
    generate_chiptune_wav(out_file)
