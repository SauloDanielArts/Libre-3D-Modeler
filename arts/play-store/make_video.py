# Makes the Google Play promo video (1920x1080, 24 fps, H.264) from mascot renders and the screenshots.
# Usage: python make_video.py <frames dir with f001.png...> <ffmpeg.exe> <out.mp4> [pt|en]
import subprocess
import sys
from pathlib import Path
from PIL import Image
from make_screenshots import Doc, background, caption, shadowed, crop, fit, TEXT, W, H, HERE

FPS = 24
HOLD = 60   # frames a screenshot stays
FADE = 12   # frames of a cross fade


def mascot_frames(src, title):
    files = sorted(Path(src).glob("f*.png"))
    # one box for all frames: the mascot does not jump when it turns
    box = None
    for f in files:
        b = Image.open(f).getbbox()
        box = b if box is None else (min(box[0], b[0]), min(box[1], b[1]), max(box[2], b[2]), max(box[3], b[3]))
    base = Doc()
    background(base)
    caption(base, *title)
    back = base.flat()
    for f in files:
        im = fit(Image.open(f).convert("RGBA").crop(box), 760, 700)
        doc = Doc()
        shadowed(doc, "Mascot", im, (W - im.width) // 2, 300)
        out = back.copy().convert("RGBA")
        for _, layer in doc.layers:
            out.alpha_composite(layer)
        out = out.convert("RGB")
        # each render frame (12 fps) shows twice
        yield out
        yield out


def main():
    src, ffmpeg, out = sys.argv[1], sys.argv[2], sys.argv[3]
    lang = sys.argv[4] if len(sys.argv) > 4 else "pt"
    shots = [Image.open(HERE / "screenshots" / lang / f"{n}.png").convert("RGB") for n in (2, 3, 4, 5, 1)]
    p = subprocess.Popen([ffmpeg, "-y", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{W}x{H}", "-r", str(FPS), "-i", "-",
                          "-c:v", "libx264", "-preset", "slow", "-crf", "24", "-pix_fmt", "yuv420p", "-movflags", "+faststart", out],
                         stdin=subprocess.PIPE)
    last = None
    for fr in mascot_frames(src, TEXT[lang][0]):
        p.stdin.write(fr.tobytes())
        last = fr
    for shot in shots:
        for k in range(FADE):
            p.stdin.write(Image.blend(last, shot, (k + 1) / FADE).tobytes())
        for _ in range(HOLD):
            p.stdin.write(shot.tobytes())
        last = shot
    p.stdin.close()
    p.wait()


if __name__ == "__main__":
    main()
