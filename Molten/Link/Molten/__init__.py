# Molten Link - (c) Bareket Studio - AGPLv3
# Tells the Molten plug-in which clips lie on its track, so cutting, moving or
# deleting in Live is seen in the plug-in right away. It only reads, never changes the set.
import os
import time

try:
    from _Framework.ControlSurface import ControlSurface
except ImportError:                      # outside Live, for the tests
    ControlSurface = object


def folder():
    base = os.environ.get("LOCALAPPDATA") or os.path.join(os.path.expanduser("~"), ".local", "share")
    return os.path.join(base, "Bareket Studio", "Molten")


def num(v):
    return repr(round(float(v), 9))


def ids_in(devices, depth=0):
    found = []
    for d in devices:
        try:
            for p in d.parameters:
                if p.name == "Molten Link":
                    span = float(p.max) - float(p.min)
                    found.append(int(round((float(p.value) - float(p.min)) / (span or 1.0) * 4095)))
                    break
            else:
                if d.name == "Molten":
                    found.append(-1)     # Molten, but its number is not shown by Live
        except Exception:
            pass
        if depth < 6:
            try:
                for c in d.chains:
                    found += ids_in(c.devices, depth + 1)
            except Exception:
                pass
    return found


def clip_line(c):
    marks = []
    warping = bool(c.warping)
    if warping:
        try:
            marks = ["%s:%s" % (num(m.beat_time), num(m.sample_time)) for m in c.warp_markers]
        except Exception:
            marks = []
    pitched = int(c.pitch_coarse) != 0 or abs(float(c.pitch_fine)) > 0.5
    busy = bool(getattr(c, "is_recording", False))
    path = str(c.file_path or "").replace("\t", " ").replace("\n", " ")
    return "\t".join(["C", num(c.start_time), num(c.end_time), str(int(bool(c.muted))), str(int(busy)), str(int(pitched)),
                      str(int(bool(c.looping))), num(c.start_marker), num(c.loop_start), num(c.loop_end),
                      str(int(warping)), ";".join(marks), path])


def describe(song):
    out = []
    for t in song.tracks:
        found = ids_in(t.devices)
        if not found:
            continue
        out.append("T\t" + ",".join(str(i) for i in found))
        try:
            clips = list(t.arrangement_clips)
        except Exception:
            clips = []
        for c in clips:
            try:
                if c.is_audio_clip:
                    out.append(clip_line(c))
            except Exception:
                pass
    return "\n".join(out)


class MoltenLink(ControlSurface):
    def __init__(self, c_instance):
        super(MoltenLink, self).__init__(c_instance)
        self._last = None
        self._written = 0.0
        self._looked = 0.0

    def update_display(self):
        super(MoltenLink, self).update_display()
        self.look()

    def look(self):
        now = time.time()
        if now - self._looked < 0.09:
            return
        self._looked = now
        try:
            text = describe(self.song())
            if text == self._last and now - self._written < 1.5:
                return
            where = folder()
            if not os.path.isdir(where):
                os.makedirs(where)
            part = os.path.join(where, "live.part")
            with open(part, "w", encoding="utf-8") as f:
                f.write("MOLTEN\t1\t%d\n%s\nEND\n" % (int(now * 1000), text))
            os.replace(part, os.path.join(where, "live.txt"))
            self._last = text
            self._written = now
        except Exception:
            pass                         # the plug-in may be reading at this very moment; the next look will do


def create_instance(c_instance):
    return MoltenLink(c_instance)
