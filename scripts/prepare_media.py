"""Prepare a 320x240 movie for the offline Zaurus player with FFmpeg."""
import argparse
from pathlib import Path
import subprocess
import tempfile


def convert(source, target):
    # ZAV1: 10 frames/s. A 320x240 RGB565 LE frame followed by 100 ms PCM.
    with tempfile.TemporaryDirectory() as tmp:
        audio = Path(tmp) / "audio.raw"
        args = ["ffmpeg", "-v", "error", "-nostdin", "-i", str(source.resolve())]
        subprocess.run(args + ["-map", "0:a:0?", "-vn", "-ac", "1", "-ar", "22050",
                               "-f", "s16le", str(audio)], check=True)
        video = args + ["-an", "-vf", "fps=10,scale=320:240:force_original_aspect_ratio=decrease,"
                        "pad=320:240:(ow-iw)/2:(oh-ih)/2", "-pix_fmt", "rgb565le", "-f", "rawvideo", "-"]
        with audio.open("rb") as pcm, target.open("xb") as out:
            try:
                out.write(b"ZAV1")
                with subprocess.Popen(video, stdout=subprocess.PIPE) as proc:
                    try:
                        while True:
                            frame = proc.stdout.read(153600)
                            if not frame:
                                break
                            if len(frame) != 153600:
                                raise ValueError("Incomplete video frame")
                            out.write(frame)
                            out.write(pcm.read(4410).ljust(4410, b"\0"))
                    finally:
                        proc.stdout.close()
                    if proc.wait() or out.tell() == 4:
                        raise ValueError("No usable video")
                out.flush()
            except BaseException:
                target.unlink()
                raise


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    convert(args.input, args.output)
