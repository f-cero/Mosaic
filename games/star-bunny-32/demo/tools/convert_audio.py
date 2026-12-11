"""Convert generated MP3 narration into the engine's tiny PCM1 ROM asset."""
import struct
import wave
from pathlib import Path
import av
import numpy as np

ROOT = Path(__file__).resolve().parents[1]
source = ROOT / "assets" / "radio_line.mp3"
output = ROOT / "assets" / "radio_line.pcm"
container = av.open(str(source))
stream = container.streams.audio[0]
resampler = av.AudioResampler(format="s16", layout="mono", rate=32000)
chunks = []
for frame in container.decode(stream):
    for converted in resampler.resample(frame):
        chunks.append(np.asarray(converted.to_ndarray()).reshape(-1).astype("<i2"))
for converted in resampler.resample(None):
    chunks.append(np.asarray(converted.to_ndarray()).reshape(-1).astype("<i2"))
samples = np.concatenate(chunks) if chunks else np.zeros(0, dtype="<i2")
if not samples.size:
    raise SystemExit("decoder produced no samples")
with output.open("wb") as f:
    f.write(struct.pack("<4sII", b"PCM1", 32000, samples.size))
    f.write(samples.tobytes())
wav_out = ROOT / "assets" / "radio_line.wav"
with wave.open(str(wav_out), "wb") as f:
    f.setnchannels(1)
    f.setsampwidth(2)
    f.setframerate(32000)
    f.writeframes(samples.tobytes())
print(f"{output}: {samples.size} mono samples at 32000 Hz ({samples.size/32000:.3f}s)")
print(f"{wav_out}: PCM16 WAV preview")
