"""Read Havok 2014 animation bundles (.hka) from Skylanders Imaginators (NX).

The game's `anims/**/<Actor>.hka` files are Havok *packfiles* (magic
57E0E057 10C0C010, contents version `hk_2014.1.0-r1`, 8-byte pointers, little
endian). Each holds one `hkaAnimationContainer` with:

  * one or more `hkaSkeleton` (bone names, parents, reference pose)
  * N `hkaSplineCompressedAnimation` (every clip of the actor, merged)
  * N `hkaAnimationBinding` (track -> bone index map, one per clip)

Clips carry NO names. Names come from the matching behaviour project,
`behaviors/**/<Actor>/<Actor>.hkp` (`hkbProjectStringData.animationFilenames`),
whose order matches the bundle order -- see `clip_names()`.

The spline decoder is a port of PredatorCZ/HavokLib's
`hka_spline_decompressor.cpp` (GPLv3), which is the reference implementation.

Usage
-----
    python Scripts/hka_anim.py --info <file.hka> [project.hkp]
"""

import math
import os
import re
import struct
import sys

PACK_MAGIC = b'\x57\xe0\xe0\x57\x10\xc0\xc0\x10'


class HkaError(Exception):
    pass


# --------------------------------------------------------------------------
# packfile container
# --------------------------------------------------------------------------
class Packfile(object):
    def __init__(self, data):
        self.d = data
        if data[:8] != PACK_MAGIC:
            raise HkaError('not a Havok packfile')
        self.ptr_size = data[0x10]
        if self.ptr_size != 8 or data[0x11] != 1:
            raise HkaError('only 64-bit little-endian packfiles are handled')
        self.num_sections = struct.unpack_from('<i', data, 0x14)[0]
        self.version = data[0x28:0x38].split(b'\0')[0].decode('latin-1')
        # hk2014 headers may carry a predicate block after the fixed 0x40.
        extra = struct.unpack_from('<H', data, 0x3E)[0]
        pos = 0x40 + (extra if data[0x3C:0x3E] != b'\xff\xff' else 0)
        self.sections = []
        for _ in range(self.num_sections):
            name = data[pos:pos + 0x13].split(b'\0')[0].decode('latin-1')
            vals = struct.unpack_from('<7I', data, pos + 0x14)
            self.sections.append({'name': name, 'start': vals[0], 'local': vals[1],
                                  'global': vals[2], 'virtual': vals[3],
                                  'exports': vals[4], 'imports': vals[5],
                                  'end': vals[6]})
            pos += 0x40
        self.ptr = {}            # absolute source -> absolute destination
        self.objects = []        # (absolute offset, class name)
        cn = self.sections[0]
        for s in self.sections:
            base = s['start']
            for o in range(base + s['local'], base + s['global'] - 7, 8):
                src, dst = struct.unpack_from('<2I', data, o)
                if src == 0xFFFFFFFF:
                    continue
                self.ptr[base + src] = base + dst
            for o in range(base + s['global'], base + s['virtual'] - 11, 12):
                src, sec, dst = struct.unpack_from('<3I', data, o)
                if src == 0xFFFFFFFF:
                    continue
                self.ptr[base + src] = self.sections[sec]['start'] + dst
            for o in range(base + s['virtual'], base + s['exports'] - 11, 12):
                src, sec, noff = struct.unpack_from('<3I', data, o)
                if src == 0xFFFFFFFF:
                    continue
                at = cn['start'] + noff
                name = data[at:data.index(b'\0', at)].decode('latin-1')
                self.objects.append((base + src, name))
        self.objects.sort()
        self.class_at = dict(self.objects)

    def cstr(self, field):
        at = self.ptr.get(field)
        if at is None:
            return None
        return self.d[at:self.d.index(b'\0', at)].decode('latin-1')

    def array(self, field):
        """hkArray -> (data offset or None, count)."""
        n = struct.unpack_from('<i', self.d, field + 8)[0]
        return self.ptr.get(field), n


# --------------------------------------------------------------------------
# spline decompression (port of HavokLib)
# --------------------------------------------------------------------------
def _pad(pos, base, align=4):
    r = (pos - base) % align
    return pos if r == 0 else pos + align - r


def _q_w(x, y, z):
    return math.sqrt(max(0.0, 1.0 - x * x - y * y - z * z))


def _read_quat(d, pos, qt):
    """-> ((x, y, z, w), new position). qt: 2=32bit 3=40bit 4=48bit 7=raw."""
    if qt == 3:                                     # 40 bit
        v = int.from_bytes(d[pos:pos + 5], 'little')
        frac = 0.000345436
        a = ((v & 0xFFF) - 2047) * frac
        b = (((v >> 12) & 0xFFF) - 2047) * frac
        c = (((v >> 24) & 0xFFF) - 2047) * frac
        shift = (v >> 36) & 3
        w = _q_w(a, b, c)
        if (v >> 38) & 1:
            w = -w
        return _place(a, b, c, w, shift), pos + 5
    if qt == 4:                                     # 48 bit
        x, y, z = struct.unpack_from('<3H', d, pos)
        frac = 0.000043161
        shift = ((y >> 14) & 2) | ((x >> 15) & 1)
        neg = (z >> 15) != 0
        a = ((x & 0x7FFF) - 0x3FFF) * frac
        b = ((y & 0x7FFF) - 0x3FFF) * frac
        c = ((z & 0x7FFF) - 0x3FFF) * frac
        w = _q_w(a, b, c)
        if neg:
            w = -w
        return _place(a, b, c, w, shift), pos + 6
    if qt == 2:                                     # 32 bit
        v = struct.unpack_from('<I', d, pos)[0]
        r = ((v >> 18) & 0x3FF) / 1023.0
        r = 1.0 - r * r
        pt = float(v & 0x3FFFF)
        phi = math.floor(math.sqrt(pt))
        theta = 0.0
        if phi > 0:
            theta = (math.pi / 4) * (pt - phi * phi) / phi
            phi = (math.pi / 2 / 511.0) * phi
        mag = math.sqrt(max(0.0, 1.0 - r * r))
        q = [math.sin(phi) * math.cos(theta) * mag,
             math.sin(phi) * math.sin(theta) * mag,
             math.cos(phi) * mag, r]
        for i, bit in enumerate((0x10000000, 0x20000000, 0x40000000, 0x80000000)):
            if v & bit:
                q[i] = -q[i]
        return tuple(q), pos + 4
    if qt == 7:
        return struct.unpack_from('<4f', d, pos), pos + 16
    raise HkaError('rotation quantization %d not handled' % qt)


def _place(a, b, c, w, shift):
    """Put the reconstructed component back where it was dropped from."""
    if shift == 0:
        return (w, a, b, c)
    if shift == 1:
        return (a, w, b, c)
    if shift == 2:
        return (a, b, w, c)
    return (a, b, c, w)


def _find_span(degree, value, n_points, knots):
    if value >= knots[n_points]:
        return n_points - 1
    low, high = degree, n_points
    mid = (low + high) // 2
    while value < knots[mid] or value >= knots[mid + 1]:
        if value < knots[mid]:
            high = mid
        else:
            low = mid
        mid = (low + high) // 2
    return mid


def _basis(span, degree, frame, knots):
    n = [1.0, 0.0, 0.0, 0.0, 0.0]
    for i in range(1, degree + 1):
        for j in range(i - 1, -1, -1):
            den = float(knots[span + i - j] - knots[span - j])
            a = (frame - knots[span - j]) / den if den else 0.0
            tmp = n[j] * a
            n[j + 1] += n[j] - tmp
            n[j] = tmp
    return n


class _Curve(object):
    """One spline (or a constant) producing a tuple per local frame."""

    def __init__(self, const=None, degree=0, knots=None, points=None):
        self.const, self.degree, self.knots, self.points = const, degree, knots, points

    def at(self, frame):
        if self.points is None:
            return self.const
        npts = len(self.points)
        span = _find_span(self.degree, frame, npts, self.knots)
        n = _basis(span, self.degree, frame, self.knots)
        dim = len(self.points[0])
        out = [0.0] * dim
        for i in range(self.degree + 1):
            p = self.points[span - i]
            w = n[i]
            for k in range(dim):
                out[k] += p[k] * w
        return tuple(out)


def _vec_track(d, pos, base, types, qt, default):
    """types: list of 3 in {'dyn','static','ident'}. -> (_Curve, new pos)."""
    if 'dyn' in types:
        n_items = struct.unpack_from('<H', d, pos)[0]
        degree = d[pos + 2]
        pos += 3
        nk = n_items + degree + 2
        knots = d[pos:pos + nk]
        pos = _pad(pos + nk, base)
        ext, const = [None] * 3, [default] * 3
        for i, t in enumerate(types):
            if t == 'dyn':
                ext[i] = struct.unpack_from('<2f', d, pos)
                pos += 8
            elif t == 'static':
                const[i] = struct.unpack_from('<f', d, pos)[0]
                pos += 4
        pts = []
        for _ in range(n_items + 1):
            p = list(const)
            for i, t in enumerate(types):
                if t != 'dyn':
                    continue
                if qt == 0:
                    f = d[pos] / 255.0
                    pos += 1
                else:
                    f = struct.unpack_from('<H', d, pos)[0] / 65535.0
                    pos += 2
                p[i] = ext[i][0] + (ext[i][1] - ext[i][0]) * f
            pts.append(tuple(p))
        return _Curve(degree=degree, knots=knots, points=pts), _pad(pos, base)
    const = [default] * 3
    for i, t in enumerate(types):
        if t == 'static':
            const[i] = struct.unpack_from('<f', d, pos)[0]
            pos += 4
    return _Curve(const=tuple(const)), pos


def _sub_types(flags):
    out = []
    for i in range(3):
        if flags & (1 << i):
            out.append('static')
        elif flags & (0x10 << i):
            out.append('dyn')
        else:
            out.append('ident')
    return out


def _decode_block(d, base, n_tracks, n_floats):
    """-> list of (pos curve, rot curve, scale curve) per transform track."""
    masks = [struct.unpack_from('<4B', d, base + 4 * i) for i in range(n_tracks)]
    pos = _pad(base + 4 * n_tracks + n_floats, base)
    out = []
    for quant, pflags, rflags, sflags in masks:
        pq, rq, sq = quant & 3, ((quant >> 2) & 0xF) + 2, (quant >> 6) & 3
        pc, pos = _vec_track(d, pos, base, _sub_types(pflags), pq, 0.0)
        if rflags & 0xF0:
            n_items = struct.unpack_from('<H', d, pos)[0]
            degree = d[pos + 2]
            pos += 3
            nk = n_items + degree + 2
            knots = d[pos:pos + nk]
            pos += nk
            if rq in (4, 6):
                pos = _pad(pos, base, 2)
            elif rq in (2, 7):
                pos = _pad(pos, base, 4)
            pts = []
            for _ in range(n_items + 1):
                q, pos = _read_quat(d, pos, rq)
                pts.append(q)
            rc = _Curve(degree=degree, knots=knots, points=pts)
        elif rflags & 0x0F:
            q, pos = _read_quat(d, pos, rq)
            rc = _Curve(const=q)
        else:
            rc = _Curve(const=(0.0, 0.0, 0.0, 1.0))
        pos = _pad(pos, base)
        sc, pos = _vec_track(d, pos, base, _sub_types(sflags), sq, 1.0)
        out.append((pc, rc, sc))
    return out


# --------------------------------------------------------------------------
# high level
# --------------------------------------------------------------------------
class Skeleton(object):
    def __init__(self, pf, off):
        d = pf.d
        self.name = pf.cstr(off + 16)
        at, n = pf.array(off + 24)
        self.parents = list(struct.unpack_from('<%dh' % n, d, at)) if n else []
        at, n = pf.array(off + 40)
        self.bones = [pf.cstr(at + 16 * i) for i in range(n)]
        at, n = pf.array(off + 56)
        self.ref = []                      # (t xyz, r xyzw, s xyz)
        for i in range(n):
            v = struct.unpack_from('<12f', d, at + 48 * i)
            self.ref.append((v[0:3], v[4:8], v[8:11]))


class Animation(object):
    def __init__(self, pf, off):
        d = pf.d
        self.pf, self.off = pf, off
        self.cls = pf.class_at.get(off)
        (self.type, self.duration, self.n_tracks,
         self.n_floats) = struct.unpack_from('<ifii', d, off + 12)
        self.track_to_bone = None
        self.skeleton_name = None
        self.blend_hint = 0
        if self.cls == 'hkaSplineCompressedAnimation':
            (self.n_frames, self.n_blocks, self.max_frames_per_block,
             self.mask_q_size, self.block_duration, self.block_inv_duration,
             self.frame_duration) = struct.unpack_from('<4i3f', d, off + 0x38)
            at, n = pf.array(off + 0x58)
            self.block_offsets = list(struct.unpack_from('<%dI' % n, d, at)) if n else []
            self.data_at, self.data_len = pf.array(off + 0x98)
        self._blocks = None

    def blocks(self):
        if self._blocks is None:
            if self.cls != 'hkaSplineCompressedAnimation':
                raise HkaError('animation class %s not handled' % self.cls)
            self._blocks = [_decode_block(self.pf.d, self.data_at + bo,
                                          self.n_tracks, self.n_floats)
                            for bo in self.block_offsets]
        return self._blocks

    def sample(self, fps=30.0):
        """-> (times, tracks) where tracks[t] = list of (pos, quat, scale)."""
        blocks = self.blocks()
        n = max(1, int(round(self.duration * fps)) + 1)
        times = [min(self.duration, i / fps) for i in range(n)]
        frame_rate = 1.0 / self.frame_duration if self.frame_duration else 30.0
        tracks = [[] for _ in range(self.n_tracks)]
        for t in times:
            b = int(t * self.block_inv_duration)
            if b >= len(blocks):
                b = len(blocks) - 1
            local = max(0.0, t - b * self.block_duration) * frame_rate
            for ti, (pc, rc, sc) in enumerate(blocks[b]):
                q = rc.at(local)
                m = math.sqrt(sum(c * c for c in q)) or 1.0
                tracks[ti].append((pc.at(local), tuple(c / m for c in q), sc.at(local)))
        return times, tracks


class Bundle(object):
    def __init__(self, path):
        self.path = path
        pf = self.pf = Packfile(open(path, 'rb').read())
        conts = [o for o, c in pf.objects if c == 'hkaAnimationContainer']
        if not conts:
            raise HkaError('no hkaAnimationContainer')
        c = conts[0]
        d = pf.d

        def ptr_array(field):
            at, n = pf.array(field)
            return [pf.ptr.get(at + 8 * i) for i in range(n)] if n else []

        self.skeletons = [Skeleton(pf, o) for o in ptr_array(c + 16)]
        self.animations = [Animation(pf, o) for o in ptr_array(c + 32)]
        by_off = {a.off: a for a in self.animations}
        for b in ptr_array(c + 48):
            a = by_off.get(pf.ptr.get(b + 24))
            if a is None:
                continue
            a.skeleton_name = pf.cstr(b + 16)
            at, n = pf.array(b + 32)
            a.track_to_bone = list(struct.unpack_from('<%dh' % n, d, at)) if n else None
            a.blend_hint = d[b + 80]


def clip_names(hkp_path):
    """Animation names from a behaviour project, in bundle order."""
    d = open(hkp_path, 'rb').read()
    return [m.group(1).decode('latin-1')
            for m in re.finditer(rb'[\\/]([A-Za-z0-9_ \-]+)\.hkx\0', d)
            if b'anims' in d[max(0, m.start() - 200):m.start()] or True][:]


def main():
    if len(sys.argv) < 3 or sys.argv[1] != '--info':
        print(__doc__)
        return 2
    b = Bundle(sys.argv[2])
    print('%s  %s' % (os.path.basename(sys.argv[2]), b.pf.version))
    for s in b.skeletons:
        print('  skeleton %-24s %d bones' % (s.name, len(s.bones)))
    for i, a in enumerate(b.animations):
        print('  anim %3d %-30s %6.3fs tracks=%-3d frames=%s blocks=%s bind=%s hint=%d skel=%s' % (
            i, a.cls, a.duration, a.n_tracks, getattr(a, 'n_frames', '?'),
            getattr(a, 'n_blocks', '?'),
            'none' if a.track_to_bone is None else len(a.track_to_bone),
            a.blend_hint, a.skeleton_name))
    return 0


if __name__ == '__main__':
    sys.exit(main())
