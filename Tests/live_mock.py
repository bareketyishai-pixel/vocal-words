# A stand-in for Live: runs the real link script against a made-up set and prints what it reports
import importlib.util, os, sys, types
here = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("Molten", os.path.join(here, "..", "Molten", "Link", "Molten", "__init__.py"))
m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
N = types.SimpleNamespace
def clip(start, end, path, begin, bpm, warping=True, **k):      # begin: seconds into the file
    b = begin * bpm / 60.0 if warping else begin
    e = b + (end - start) * (1 if warping else 60.0 / bpm)
    marks = [N(beat_time=0.0, sample_time=0.0), N(beat_time=0.03125, sample_time=0.03125 * 60.0 / bpm)] if warping else []
    d = dict(start_time=start, end_time=end, muted=False, is_recording=False, pitch_coarse=0, pitch_fine=0.0, looping=False, start_marker=b, loop_start=b, loop_end=e, warping=warping, warp_markers=marks, file_path=path, is_audio_clip=True)
    d.update(k); return N(**d)
ident, path, bpm, what = int(sys.argv[1]), sys.argv[2], float(sys.argv[3]), sys.argv[4]
clips = {"whole": [clip(4, 14, path, 0, bpm)], "unwarped": [clip(4, 14, path, 0, bpm, False)],
         "cut": [clip(4, 6.4, path, 0, bpm), clip(10, 14, path, 6 * 60 / bpm, bpm)],
         "moved": [clip(4, 6.4, path, 0, bpm), clip(12, 16, path, 6 * 60 / bpm, bpm)],
         "none": [], "recording": [clip(4, 9, path, 0, bpm, True, is_recording=True)],
         "loop": [clip(0, 12, path, 0, bpm, True, looping=True, loop_start=1.0, loop_end=5.0, start_marker=2.0)]}[what]
dev = N(name="Molten", parameters=[N(name="Device On", value=1.0, min=0.0, max=1.0), N(name="Molten Link", value=ident / 4095.0, min=0.0, max=1.0)])
rack = N(name="Rack", parameters=[], chains=[N(devices=[dev])])
other = N(devices=[N(name="Molten", parameters=[N(name="Molten Link", value=0.5 if ident != 2048 else 0.25, min=0.0, max=1.0)])], arrangement_clips=[clip(0, 4, "C:/other.wav", 0, bpm)])
song = N(tracks=[N(devices=[], arrangement_clips=[]), other, N(devices=[rack], arrangement_clips=clips)])
print("MOLTEN\t1\t1\n%s\nEND" % m.describe(song))
