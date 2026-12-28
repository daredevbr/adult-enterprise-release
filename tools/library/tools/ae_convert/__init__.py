"""Conversão offline por pacote. O chamador decide se e quando ativar o resultado."""
import hashlib
import math
import os
from pathlib import Path
import re
import stat
import struct

from tools.ae_catalog.catalog import build, encoded
from tools.ae_catalog.clips import Problem, check, plain, read_bytes, read_clip
from tools.ae_scratch import ScratchDirectory


_FORMATS = {"ww": {".package"}, "slal": {".json"}, "vam": {".var", ".json", ".vap", ".bvh"}}
_LIMITS = {".package": 256 << 20, ".var": 64 << 20}
_MAX_FRAMES = 60000
_PELVIS_HEIGHT_M = {"ww": .992, "vam": .985}


def _path(value, *, new=False):
    path = Path(value)
    check(".." not in path.parts and (not path.drive or path.is_absolute())
          and not path.drive.startswith("\\\\"), "unsafe_path")
    path = path.absolute()
    for part in path.parts[1:]:
        reserved = os.path.isreserved(part) if hasattr(os.path, "isreserved") else Path(part).is_reserved()
        check(not reserved and ":" not in part and not part.endswith((" ", ".")), "unsafe_path")
    for parent in reversed(path.parents):
        check(stat.S_ISDIR(plain(parent).st_mode), "unsafe_path")
    if new:
        check(not os.path.lexists(path), "output_exists")
    else:
        plain(path)
    return path


def _write_json(path, data):
    with path.open("xb") as stream:
        stream.write(encoded(data))


def _write_motion(path, ev, position, duration, loop, height):
    from . import oanim_writer, ostim_retarget

    q = ev["q_deltas"]
    spine = ostim_retarget.compute_spine0_off(q[:, 0], q[:, 1])
    oanim_writer.write_oanim_v2(path, position, q[:, 0], spine, q, ev["slot_ids"],
                                duration, loop, height)


class _Pack:
    def __init__(self, root, pack, source):
        self.root, self.pack, self.source = root, pack, source
        self.animations = root / "animations"
        self.definitions = root / "data" / "scenes"
        self.animations.mkdir(parents=True)
        self.definitions.mkdir(parents=True)
        self.scenes, self.clips = {}, {}
        self.frames = 0
        self.total_bytes = 0
        self.forward, self.previous = {}, {}

    def add(self, key, name, actors, tracks, duration, *, source, tags=(), actions=(),
            furniture="none", loop=True):
        check(0 < len(actors) == len(tracks) <= 8 and len(self.scenes) < 4096, "invalid_layout")
        check(math.isfinite(duration) and duration > 0, "invalid_duration")
        fmt = self.source["format"]
        # Nunca interpolar um nome externo num caminho. A identidade independe da ordem de leitura.
        digest = hashlib.sha256(encoded([self.pack, fmt, key.casefold()])).hexdigest()
        sid = f"{fmt}_{digest[:24]}"
        check(sid not in self.scenes, "ambiguous_id")
        if fmt != "slal":
            from .ostim_retarget import align_group_stage

            positions, _ = align_group_stage([t["pelvis_pos"] for t in tracks],
                                             [t["support_pts"] for t in tracks],
                                             preserve_near_zero_floor=furniture == "none")
        hashes = []
        for slot, track in enumerate(tracks):
            stem = f"{sid}_{slot}"
            path = self.animations / (stem + ".oanim")
            if fmt == "slal":
                raw = read_bytes(track, 12 << 20)
                check(self.total_bytes + len(raw) <= 128 << 20, "output_limit")
                with path.open("xb") as stream:
                    stream.write(raw)
            else:
                _write_motion(path, track, positions[slot], duration, loop, _PELVIS_HEIGHT_M[fmt])
            meta = read_clip(path)
            self.total_bytes += meta["bytes"]
            check(math.isclose(meta["duration"], duration, abs_tol=1e-6, rel_tol=1e-7)
                  and meta["looping"] == loop, "incompatible_tracks")
            self.frames += meta["numFrames"]
            check(meta["numFrames"] <= 3600 and self.frames <= _MAX_FRAMES, "frame_limit")
            hashes.append(hashlib.sha256(path.read_bytes()).hexdigest())
            self.clips[stem] = dict(meta, pack=self.pack, sourceFormat=fmt,
                                    sourceRel=track.name if fmt == "slal" else self.source["file"],
                                    path=f"animations/{path.name}", sha256=hashes[-1])
        rates = [.75, 1., 1.35] if fmt == "ww" else [1.]
        # A revisão de correções locais inclui o conteúdo, sem trocar a chave do favorito.
        self.scenes[sid] = dict(
            name=name, modpack=self.pack, length=duration,
            source=dict(source, format=fmt, trackSha256=hashes),
            actors=[dict(actor, animationIndex=i) for i, actor in enumerate(actors)],
            tags=sorted(set(tags)), actions=list(actions), navigations=[],
            speeds=[dict(animation=sid, playbackSpeed=r, displaySpeed=r) for r in rates],
            defaultSpeed=rates.index(1.))
        if furniture != "none":
            self.scenes[sid]["furniture"] = furniture
        return sid

    def link(self, before, after):
        # A sequência do AE deve ser linear. Jamais fechar a última etapa na primeira.
        check(before != after and before not in self.forward and after not in self.previous,
              "ambiguous_series")
        a, b = self.scenes[before], self.scenes[after]
        check(a.get("furniture") == b.get("furniture") and
              [p.get("intendedSex") for p in a["actors"]] ==
              [p.get("intendedSex") for p in b["actors"]], "incompatible_series")
        self.forward[before], self.previous[after] = after, before
        a["source"]["sequence"] = "declared"
        a["navigations"].append(dict(destination=after, description="Next", priority=1))
        b["navigations"].append(dict(destination=before, description="Prev", priority=3))

    def _validate_series(self):
        visited = 0
        for sid in self.scenes.keys() - self.previous.keys():
            length = 0
            while sid:
                length += 1
                check(length <= 256, "series_limit")
                visited += 1
                sid = self.forward.get(sid)
        check(visited == len(self.scenes), "cyclic_series")

    def finish(self):
        check(self.scenes, "no_scenes")
        self._validate_series()
        for sid, scene in self.scenes.items():
            _write_json(self.definitions / (sid + ".json"), scene)
        _write_json(self.animations / "manifest.json",
                    dict(version=2, source=self.source, animations=self.clips, clipCount=len(self.clips)))
        _, counts = build({self.pack: self.root})
        check(counts == dict(scenes=len(self.scenes), clips=len(self.clips)), "catalog_mismatch")
        return counts


def convert(path, output, pack_id, format, *, clips=None):
    """Cria uma nova raiz de pacote validada. Retorna só os totais do catálogo."""
    check(isinstance(pack_id, str) and re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9_.-]{0,63}", pack_id)
          and not pack_id.endswith("."), "invalid_pack")
    src = _path(path)
    output = _path(output, new=True)
    suffix = src.suffix.lower()
    check(suffix in _FORMATS.get(format, ()) and (clips is not None) == (format == "slal"),
          "invalid_input")
    if clips is not None:
        clips = _path(clips)
        check(clips not in output.parents, "unsafe_path")
    data = read_bytes(src, _LIMITS.get(suffix, (8 if format == "slal" else 16) << 20))
    origin = dict(format=format, file=src.name, sha256=hashlib.sha256(data).hexdigest(),
                  license="unknown", converter="AE-OSTIM56",
                  upstream="baf15f5f" if format == "ww" else "a5c8b03f")
    with ScratchDirectory(dir=output.parent, prefix=".ae-convert-") as folder:
        stage = Path(folder) / "pack"
        sink = _Pack(stage, pack_id.lower(), origin)
        try:
            if format == "slal":
                from . import slal
                slal.convert(data, clips, sink)
            elif format == "ww":
                from . import ww
                ww.convert(data, sink)
            else:
                from . import vam
                vam.convert(data, suffix, sink)
            counts = sink.finish()
        except Problem:
            raise
        except ModuleNotFoundError as exc:
            if exc.name == "numpy":
                raise Problem("numpy_required") from None
            raise
        except (ValueError, TypeError, LookupError, ArithmeticError, struct.error, RecursionError):
            raise Problem("invalid_data") from None
        # Mesmo volume, sem publicar caminhos temporários no índice ativo.
        stage.rename(_path(output, new=True))
        return counts
