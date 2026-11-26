#!/usr/bin/env python3
"""T33: build the embedded SPIR-V catalog (src/render/vulkan_shaders.h) without an external compiler.

Why a self-contained assembler: the machine/CI that builds the project has no glslc/glslang and the
installed dxc.exe is built without SPIR-V code generation ("SPIR-V CodeGen not available").
build-linux.bat must not depend on a shader compiler, so the 18 catalog shaders + the Display Gamma
PWL present pass are described below as straight-line SSA programs (every HLSL line of
src/render/d3d12_shaders.h kept as a comment next to its translation) and assembled directly into
SPIR-V 1.0 (Vulkan 1.0 profile, Shader + ImageQuery capabilities only, no control flow).

Inputs : this file (the shader source) and src/render/d3d12_shaders.h (parity check of HLSL entries).
Output : src/render/vulkan_shaders.h  (20 modules: vs0 vs1 bink_vs ps0..ps12 bink_ps0 bink_ps1
         present_vs present_ps). The header records the SHA-256 of this script and of every module.
Modes  :
  python scripts/compile_vulkan_shaders.py            regenerate src/render/vulkan_shaders.h
  python scripts/compile_vulkan_shaders.py --check    regenerate in memory, compare byte-for-byte with
                                                      the file on disk, run the structural validator;
                                                      non-zero exit on any difference (no tools needed)
  python scripts/compile_vulkan_shaders.py --dump DIR write DIR/<name>.spv for external validation:
                                                      spirv-val --target-env vulkan1.0 DIR/<name>.spv
Vulkan Y convention: every vertex stage negates gl_Position.y (what dxc -fvk-invert-y does) so the
D3D clip-space maths of TransformPosition lands on Vulkan's Y-down framebuffer with a normal
(positive-height) viewport.
"""
import argparse
import hashlib
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HEADER_PATH = ROOT / 'src/render/vulkan_shaders.h'
D3D12_HEADER = ROOT / 'src/render/d3d12_shaders.h'

# ---------------------------------------------------------------------------------------------
# SPIR-V constants (spec 1.0 + GLSL.std.450)
# ---------------------------------------------------------------------------------------------
MAGIC = 0x07230203
VERSION_1_0 = 0x00010000
GENERATOR = 0  # unregistered generator id

OP = dict(
    Name=5, ExtInstImport=11, ExtInst=12, MemoryModel=14, EntryPoint=15, ExecutionMode=16,
    Capability=17, TypeVoid=19, TypeBool=20, TypeInt=21, TypeFloat=22, TypeVector=23,
    TypeImage=25, TypeSampler=26, TypeSampledImage=27, TypeArray=28, TypeStruct=30,
    TypePointer=32, TypeFunction=33, Constant=43, ConstantComposite=44, Function=54,
    FunctionEnd=56, Variable=59, Load=61, Store=62, AccessChain=65, Decorate=71,
    MemberDecorate=72, VectorShuffle=79, CompositeConstruct=80, CompositeExtract=81,
    SampledImage=86, ImageSampleImplicitLod=87, ImageFetch=95, ImageQuerySizeLod=103,
    ConvertFToS=110, ConvertUToF=112, Bitcast=124, FNegate=127, ISub=130, FAdd=129, FSub=131,
    FMul=133, FDiv=136, VectorTimesScalar=142, Dot=148, LogicalOr=166, Select=169,
    FOrdLessThan=184, FOrdGreaterThan=186, ShiftLeftLogical=196, BitwiseAnd=199, Label=248,
    Return=253,
)
OPNAME = {v: k for k, v in OP.items()}
GLSL = dict(FAbs=4, Floor=8, FMax=40, SClamp=45)

CAP_SHADER, CAP_IMAGE_QUERY = 1, 50
STORAGE = dict(UniformConstant=0, Input=1, Uniform=2, Output=3)
DEC = dict(Block=2, ArrayStride=6, BuiltIn=11, Location=30, Binding=33, DescriptorSet=34, Offset=35)
BUILTIN = dict(Position=0, VertexIndex=42)
MODEL_VERTEX, MODEL_FRAGMENT = 0, 4
EXEC_ORIGIN_UPPER_LEFT = 7
IMAGE_OPERAND_LOD = 0x2

# Descriptor set 0 layout shared by every pipeline (see vulkan_backend.cpp).
BINDING_UBO, BINDING_TEX0, BINDING_SAMPLER = 0, 1, 4

F, I, U, B = ('f',), ('i',), ('u',), ('b',)


def vec(base, n):
    return ('v', base, n)


def is_vec(t):
    return t[0] == 'v'


def base_of(t):
    return t[1] if is_vec(t) else t


def width_of(t):
    return t[2] if is_vec(t) else 1


def words_str(s):
    raw = s.encode('utf-8') + b'\0'
    raw += b'\0' * (-len(raw) % 4)
    return list(struct.unpack('<%dI' % (len(raw) // 4), raw))


def inst(op, *operands):
    ops = [w for o in operands for w in (o if isinstance(o, list) else [o])]
    return [((len(ops) + 1) << 16) | op] + ops


def f32_bits(x):
    return struct.unpack('<I', struct.pack('<f', x))[0]


# ---------------------------------------------------------------------------------------------
# Module / expression builder
# ---------------------------------------------------------------------------------------------
class V:
    """SSA value: result id + static type."""
    __slots__ = ('m', 'id', 't')

    def __init__(self, m, rid, t):
        self.m, self.id, self.t = m, rid, t

    def __add__(self, o): return self.m.arith('FAdd', self, o)
    def __radd__(self, o): return self.m.arith('FAdd', o, self)
    def __sub__(self, o): return self.m.arith('FSub', self, o)
    def __rsub__(self, o): return self.m.arith('FSub', o, self)
    def __mul__(self, o): return self.m.mul(self, o)
    def __rmul__(self, o): return self.m.mul(o, self)
    def __truediv__(self, o): return self.m.arith('FDiv', self, o)
    def __neg__(self): return self.m.emit('FNegate', self.t, self)
    def __gt__(self, o): return self.m.cmp('FOrdGreaterThan', self, o)
    def __lt__(self, o): return self.m.cmp('FOrdLessThan', self, o)
    def __or__(self, o): return self.m.emit('LogicalOr', B, self, o)

    def __getattr__(self, name):
        if name and set(name) <= set('xyzw') or set(name) <= set('rgba'):
            return self.m.swizzle(self, name)
        raise AttributeError(name)


class Module:
    def __init__(self, stage, entry):
        self.stage, self.entry = stage, entry
        self.next_id = 1
        self.caps = [CAP_SHADER]
        self.decor = []
        self.glob = []
        self.body = []
        self.types = {}
        self.consts = {}
        self.interface = []
        self.glsl_id = None
        self.vars = {}
        self.loaded = {}
        self.names = []
        self.fn_id = None

    def nid(self):
        rid = self.next_id
        self.next_id += 1
        return rid

    # -- types ------------------------------------------------------------------------------
    def tid(self, t):
        if t in self.types:
            return self.types[t]
        kind = t[0]
        if kind == 'f':
            rid = self.nid(); self.glob.append(inst(OP['TypeFloat'], rid, 32))
        elif kind == 'i':
            rid = self.nid(); self.glob.append(inst(OP['TypeInt'], rid, 32, 1))
        elif kind == 'u':
            rid = self.nid(); self.glob.append(inst(OP['TypeInt'], rid, 32, 0))
        elif kind == 'b':
            rid = self.nid(); self.glob.append(inst(OP['TypeBool'], rid))
        elif kind == 'void':
            rid = self.nid(); self.glob.append(inst(OP['TypeVoid'], rid))
        elif kind == 'v':
            base = self.tid(t[1])
            rid = self.nid(); self.glob.append(inst(OP['TypeVector'], rid, base, t[2]))
        elif kind == 'img':
            ft = self.tid(F)
            rid = self.nid()
            self.glob.append(inst(OP['TypeImage'], rid, ft, 1, 0, 0, 0, 1, 0))  # 2D, sampled, Unknown
        elif kind == 'samp':
            rid = self.nid(); self.glob.append(inst(OP['TypeSampler'], rid))
        elif kind == 'simg':
            img = self.tid(('img',))
            rid = self.nid(); self.glob.append(inst(OP['TypeSampledImage'], rid, img))
        elif kind == 'ps_c_array':
            v4 = self.tid(vec(F, 4))
            n = self.cid(U, 68)
            rid = self.nid(); self.glob.append(inst(OP['TypeArray'], rid, v4, n))
            self.decor.append(inst(OP['Decorate'], rid, DEC['ArrayStride'], 16))
        elif kind == 'drawcb':
            v4 = self.tid(vec(F, 4))
            arr = self.tid(('ps_c_array',))
            rid = self.nid(); self.glob.append(inst(OP['TypeStruct'], rid, v4, v4, v4, v4, arr))
            self.decor.append(inst(OP['Decorate'], rid, DEC['Block']))
            for i in range(5):
                self.decor.append(inst(OP['MemberDecorate'], rid, i, DEC['Offset'], 16 * i))
        elif kind == 'ptr':
            pointee = self.tid(t[2])
            rid = self.nid(); self.glob.append(inst(OP['TypePointer'], rid, STORAGE[t[1]], pointee))
        elif kind == 'fn':
            void = self.tid(('void',))
            rid = self.nid(); self.glob.append(inst(OP['TypeFunction'], rid, void))
        else:
            raise ValueError(t)
        self.types[t] = rid
        return rid

    def cid(self, t, value):
        key = (t, value if t != F else f32_bits(value))
        if key in self.consts:
            return self.consts[key]
        tid = self.tid(t)
        rid = self.nid()
        if t == F:
            self.glob.append(inst(OP['Constant'], tid, rid, f32_bits(value)))
        else:
            self.glob.append(inst(OP['Constant'], tid, rid, value & 0xFFFFFFFF))
        self.consts[key] = rid
        return rid

    def const(self, t, value):
        """Scalar or splat/explicit vector constant as a V."""
        if is_vec(t):
            vals = value if isinstance(value, (list, tuple)) else [value] * t[2]
            parts = [self.cid(t[1], v) for v in vals]
            key = (t, tuple(parts))
            if key not in self.consts:
                tid = self.tid(t)
                rid = self.nid()
                self.glob.append(inst(OP['ConstantComposite'], tid, rid, parts))
                self.consts[key] = rid
            return V(self, self.consts[key], t)
        return V(self, self.cid(t, value), t)

    # -- variables / interface ----------------------------------------------------------------
    def _var(self, key, vtype, storage):
        if key in self.vars:
            return self.vars[key]
        ptr = self.tid(('ptr', storage, vtype))
        rid = self.nid()
        self.glob.append(inst(OP['Variable'], ptr, rid, STORAGE[storage]))
        self.vars[key] = rid
        if storage in ('Input', 'Output'):
            self.interface.append(rid)
        return rid

    def stage_input(self, location, t):
        rid = self._var(('in', location), t, 'Input')
        self.decor.append(inst(OP['Decorate'], rid, DEC['Location'], location))
        return self.load(rid, t)

    def builtin_input(self, builtin, t):
        key = ('bin', builtin)
        fresh = key not in self.vars
        rid = self._var(key, t, 'Input')
        if fresh:
            self.decor.append(inst(OP['Decorate'], rid, DEC['BuiltIn'], BUILTIN[builtin]))
        return self.load(rid, t)

    def stage_output(self, location, value):
        rid = self._var(('out', location), value.t, 'Output')
        self.decor.append(inst(OP['Decorate'], rid, DEC['Location'], location))
        self.body.append(inst(OP['Store'], rid, value.id))

    def builtin_output(self, builtin, value):
        rid = self._var(('bout', builtin), value.t, 'Output')
        self.decor.append(inst(OP['Decorate'], rid, DEC['BuiltIn'], BUILTIN[builtin]))
        self.body.append(inst(OP['Store'], rid, value.id))

    def load(self, ptr_id, t):
        rid = self.nid()
        self.body.append(inst(OP['Load'], self.tid(t), rid, ptr_id))
        return V(self, rid, t)

    # -- descriptor resources -----------------------------------------------------------------
    def _ubo(self):
        if 'ubo' not in self.vars:
            rid = self._var('ubo', ('drawcb',), 'Uniform')
            self.decor.append(inst(OP['Decorate'], rid, DEC['DescriptorSet'], 0))
            self.decor.append(inst(OP['Decorate'], rid, DEC['Binding'], BINDING_UBO))
        return self.vars['ubo']

    def ubo_vec4(self, member):
        """DrawCB.{vs_c0,vp_params,pa_params,depth_params} (member 0..3)."""
        key = ('ubo4', member)
        if key not in self.loaded:
            var = self._ubo()
            ptr = self.tid(('ptr', 'Uniform', vec(F, 4)))
            chain = self.nid()
            self.body.append(inst(OP['AccessChain'], ptr, chain, var, self.cid(I, member)))
            self.loaded[key] = self.load(chain, vec(F, 4))
        return self.loaded[key]

    def ps_c(self, index):
        key = ('psc', index)
        if key not in self.loaded:
            var = self._ubo()
            ptr = self.tid(('ptr', 'Uniform', vec(F, 4)))
            chain = self.nid()
            self.body.append(inst(OP['AccessChain'], ptr, chain, var, self.cid(I, 4),
                                  self.cid(I, index)))
            self.loaded[key] = self.load(chain, vec(F, 4))
        return self.loaded[key]

    def _image(self, slot):
        key = ('img', slot)
        if key not in self.loaded:
            if key not in self.vars:
                rid = self._var(key, ('img',), 'UniformConstant')
                self.decor.append(inst(OP['Decorate'], rid, DEC['DescriptorSet'], 0))
                self.decor.append(inst(OP['Decorate'], rid, DEC['Binding'], BINDING_TEX0 + slot))
            self.loaded[key] = self.load(self.vars[key], ('img',))
        return self.loaded[key]

    def _sampler(self):
        if 'samp' not in self.loaded:
            rid = self._var('samp', ('samp',), 'UniformConstant')
            self.decor.append(inst(OP['Decorate'], rid, DEC['DescriptorSet'], 0))
            self.decor.append(inst(OP['Decorate'], rid, DEC['Binding'], BINDING_SAMPLER))
            self.loaded['samp'] = self.load(rid, ('samp',))
        return self.loaded['samp']

    def sample(self, slot, uv):
        img, smp = self._image(slot), self._sampler()
        si = self.nid()
        self.body.append(inst(OP['SampledImage'], self.tid(('simg',)), si, img.id, smp.id))
        rid = self.nid()
        self.body.append(inst(OP['ImageSampleImplicitLod'], self.tid(vec(F, 4)), rid, si, uv.id))
        return V(self, rid, vec(F, 4))

    def fetch(self, slot, coord):
        img = self._image(slot)
        rid = self.nid()
        self.body.append(inst(OP['ImageFetch'], self.tid(vec(F, 4)), rid, img.id, coord.id,
                              IMAGE_OPERAND_LOD, self.cid(I, 0)))
        return V(self, rid, vec(F, 4))

    def image_size(self, slot):
        if CAP_IMAGE_QUERY not in self.caps:
            self.caps.append(CAP_IMAGE_QUERY)
        img = self._image(slot)
        rid = self.nid()
        self.body.append(inst(OP['ImageQuerySizeLod'], self.tid(vec(U, 2)), rid, img.id,
                              self.cid(I, 0)))
        return V(self, rid, vec(U, 2))

    # -- arithmetic ---------------------------------------------------------------------------
    def coerce(self, x, like=None):
        if isinstance(x, V):
            return x
        return self.const(F, float(x))

    def emit(self, opname, t, *args):
        rid = self.nid()
        ids = [a.id if isinstance(a, V) else a for a in args]
        self.body.append(inst(OP[opname], self.tid(t), rid, ids))
        return V(self, rid, t)

    def splat(self, s, n):
        return self.emit('CompositeConstruct', vec(base_of(s.t), n), *([s] * n))

    def arith(self, opname, a, b):
        a, b = self.coerce(a), self.coerce(b)
        if a.t != b.t:
            if is_vec(a.t) and not is_vec(b.t):
                b = self.splat(b, width_of(a.t))
            elif is_vec(b.t) and not is_vec(a.t):
                a = self.splat(a, width_of(b.t))
        assert a.t == b.t, (opname, a.t, b.t)
        return self.emit(opname, a.t, a, b)

    def mul(self, a, b):
        a, b = self.coerce(a), self.coerce(b)
        if is_vec(a.t) and not is_vec(b.t):
            return self.emit('VectorTimesScalar', a.t, a, b)
        if is_vec(b.t) and not is_vec(a.t):
            return self.emit('VectorTimesScalar', b.t, b, a)
        return self.arith('FMul', a, b)

    def cmp(self, opname, a, b):
        a, b = self.coerce(a), self.coerce(b)
        assert a.t == b.t == F
        return self.emit(opname, B, a, b)

    def ext(self, name, t, *args):
        if self.glsl_id is None:
            self.glsl_id = self.nid()
        rid = self.nid()
        ids = [a.id if isinstance(a, V) else a for a in args]
        self.body.append(inst(OP['ExtInst'], self.tid(t), rid, self.glsl_id, GLSL[name], ids))
        return V(self, rid, t)

    def fmax(self, a, b):
        a, b = self.coerce(a), self.coerce(b)
        return self.ext('FMax', a.t, a, b)

    def fabs(self, a):
        return self.ext('FAbs', a.t, a)

    def floor(self, a):
        return self.ext('Floor', a.t, a)

    def select(self, cond, a, b):
        a, b = self.coerce(a), self.coerce(b)
        assert a.t == b.t
        if is_vec(a.t):
            n = width_of(a.t)
            cond = self.emit('CompositeConstruct', vec(B, n), *([cond] * n))
        return self.emit('Select', a.t, cond, a, b)

    def dot(self, a, b):
        return self.emit('Dot', F, a, b)

    def swizzle(self, v, comps):
        order = 'xyzw' if set(comps) <= set('xyzw') else 'rgba'
        idx = [order.index(c) for c in comps]
        if len(idx) == 1:
            return self.emit('CompositeExtract', base_of(v.t), v, idx[0])
        return self.emit('VectorShuffle', vec(base_of(v.t), len(idx)), v, v, *idx)

    def make_vec(self, *parts):
        parts = [self.coerce(p) for p in parts]
        n = sum(width_of(p.t) for p in parts)
        return self.emit('CompositeConstruct', vec(F, n), *parts)

    # -- finish -------------------------------------------------------------------------------
    def assemble(self):
        void_fn = self.tid(('fn',))
        void = self.tid(('void',))
        self.fn_id = self.nid()
        label = self.nid()
        out = []
        for cap in self.caps:
            out.append(inst(OP['Capability'], cap))
        if self.glsl_id is not None:
            out.append(inst(OP['ExtInstImport'], self.glsl_id, words_str('GLSL.std.450')))
        out.append(inst(OP['MemoryModel'], 0, 1))  # Logical, GLSL450
        model = MODEL_VERTEX if self.stage == 'vs' else MODEL_FRAGMENT
        out.append(inst(OP['EntryPoint'], model, self.fn_id, words_str(self.entry), self.interface))
        if self.stage == 'ps':
            out.append(inst(OP['ExecutionMode'], self.fn_id, EXEC_ORIGIN_UPPER_LEFT))
        out.append(inst(OP['Name'], self.fn_id, words_str(self.entry)))
        out.extend(self.decor)
        out.extend(self.glob)
        out.append(inst(OP['Function'], void, self.fn_id, 0, void_fn))
        out.append(inst(OP['Label'], label))
        out.extend(self.body)
        out.append(inst(OP['Return']))
        out.append(inst(OP['FunctionEnd']))
        words = [MAGIC, VERSION_1_0, GENERATOR, self.next_id, 0]
        for chunk in out:
            words.extend(chunk)
        return words


# ---------------------------------------------------------------------------------------------
# Shader programs. Each HLSL line (src/render/d3d12_shaders.h) is kept as a comment.
# ---------------------------------------------------------------------------------------------
def transform_position(m, p):
    """float4 TransformPosition(float4 p) -- both branches evaluated, picked with OpSelect."""
    vp, pa, dp = m.ubo_vec4(1), m.ubo_vec4(2), m.ubo_vec4(3)
    px, py, pz, pw = p.x, p.y, p.z, p.w
    vpw = m.fmax(vp.z, 1.0)        # max(vp_params.z, 1.0)
    vph = m.fmax(vp.w, 1.0)        # max(vp_params.w, 1.0)
    # if (pa_params.x > 0.5) { shift_ndc = (pa_params.w * 2.0) / max(vp_params.z, 1.0);
    #   return float4(px + shift_ndc * pw, py, pz, pw); }
    shift = (pa.w * 2.0) / vpw
    a = m.make_vec(px + shift * pw, py, pz, pw)
    # sx = px + pa_params.y + pa_params.w;  sy = py + pa_params.z;
    sx = px + pa.y + pa.w
    sy = py + pa.z
    # ndc_x = ((sx - vp_params.x) / max(vp_params.z, 1.0)) * 2.0 - 1.0;
    ndc_x = ((sx - vp.x) / vpw) * 2.0 - 1.0
    # ndc_y = 1.0 - ((sy - vp_params.y) / max(vp_params.w, 1.0)) * 2.0;
    ndc_y = 1.0 - ((sy - vp.y) / vph) * 2.0
    # z_span = depth_params.y - depth_params.x;
    # ndc_z = (abs(z_span) > 1e-6) ? ((pz - depth_params.x) / z_span) : pz;
    z_span = dp.y - dp.x
    ndc_z = m.select(m.fabs(z_span) > 1e-6, (pz - dp.x) / z_span, pz)
    # w_val = (abs(pw) > 1e-6) ? pw : 1.0;
    w_val = m.select(m.fabs(pw) > 1e-6, pw, 1.0)
    b = m.make_vec(ndc_x * w_val, ndc_y * w_val, ndc_z * w_val, w_val)
    return m.select(pa.x > 0.5, a, b)


def emit_vertex_outputs(m, pos):
    # Vulkan: negate Y (== dxc -fvk-invert-y) so D3D clip space maps onto the Y-down framebuffer.
    flipped = m.make_vec(pos.x, -pos.y, pos.z, pos.w)
    m.builtin_output('Position', flipped)


def vs_common(m, position_fn):
    pos = m.stage_input(0, vec(F, 4))
    col = m.stage_input(1, vec(F, 4))
    uv = m.stage_input(2, vec(F, 2))
    emit_vertex_outputs(m, position_fn(m, pos))
    m.stage_output(0, col)  # o.col = input.col
    m.stage_output(1, uv)   # o.uv = input.uv


def vs0(m):
    def pos_fn(m, pos):
        vs_c0 = m.ubo_vec4(0)
        # p.x = p.x * vs_c0.z + vs_c0.x;  p.y = p.y * vs_c0.w + vs_c0.y;
        px = pos.x * vs_c0.z + vs_c0.x
        py = pos.y * vs_c0.w + vs_c0.y
        return transform_position(m, m.make_vec(px, py, pos.z, pos.w))
    vs_common(m, pos_fn)


def vs1(m):
    vs_common(m, lambda m, pos: transform_position(m, pos))


def bink_vs(m):
    # TransformPosition(float4(input.pos.xyz, 1.0))
    vs_common(m, lambda m, pos: transform_position(m, m.make_vec(pos.xyz, 1.0)))


def ps_inputs(m, col=True, uv=True):
    return (m.stage_input(0, vec(F, 4)) if col else None,
            m.stage_input(1, vec(F, 2)) if uv else None)


def ps0(m):
    col, uv = ps_inputs(m)
    t = m.sample(0, uv)                       # float4 t = tex0.Sample(samp0, input.uv);
    a = t.a * col.a                           # float a = t.a * input.col.a;
    flat = m.ps_c(50).x > 0.0                 # if (ps_c[50].x > 0.0) return float4(col.rgb, a);
    rgb = m.select(flat, col.rgb, t.rgb * col.rgb)
    m.stage_output(0, m.make_vec(rgb, a))


def ps1(m):
    col, _ = ps_inputs(m, uv=False)           # return input.col;
    m.stage_output(0, col)


def ps2(m):
    col, uv = ps_inputs(m)
    t = m.sample(0, uv)
    tv = t * col                              # float4 tv = t * input.col;
    lum = m.dot(tv.rgb, m.const(vec(F, 3), [0.299, 0.587, 0.114]))
    c1 = m.ps_c(1)
    k = -c1.z * 2.0 + 1.0                     # float k = -ps_c[1].z * 2.0 + 1.0;
    scale = c1.y * 2.0                        # float scale = ps_c[1].y * 2.0;
    lum3 = m.splat(lum, 3)
    mixed = tv.rgb + (lum3 - tv.rgb) * k      # lerp(tv.rgb, lum.xxx, k)
    m.stage_output(0, m.make_vec(mixed * scale, tv.a))


def yuv_to_rgb_ps34(y, u, v):
    # y16 = 1.164 * y - 0.07275; r = y16 + 1.596*v - 0.798;
    # g = y16 - (0.391*u - 0.1955) - (0.813*v - 0.4065); b = y16 + 2.018*u - 1.009;
    y16 = y * 1.164 - 0.07275
    r = y16 + v * 1.596 - 0.798
    g = y16 - (u * 0.391 - 0.1955) - (v * 0.813 - 0.4065)
    b = y16 + u * 2.018 - 1.009
    return r, g, b


def ps3(m):
    col, uv = ps_inputs(m)
    half_uv = uv * 0.5
    y = m.sample(0, uv).x
    u = m.sample(1, half_uv).x
    v = m.sample(2, half_uv).x
    r, g, b = yuv_to_rgb_ps34(y, u, v)
    rgb = m.make_vec(r, g, b) * col.rgb
    m.stage_output(0, m.make_vec(rgb, col.a))


def ps4(m):
    col, uv = ps_inputs(m)
    yuv = m.sample(0, uv)
    r, g, b = yuv_to_rgb_ps34(yuv.x, yuv.y, yuv.z)   # u = yuv.g, v = yuv.b
    rgb = m.make_vec(r, g, b) * col.rgb
    m.stage_output(0, m.make_vec(rgb, col.a))


def ps5(m):
    _, uv = ps_inputs(m, col=False)
    total = m.const(vec(F, 4), 0.0)
    for i in range(16):                       # sum += tex0.Sample(samp0, uv + ps_c[i].xy);
        total = total + m.sample(0, uv + m.ps_c(i).xy)
    m.stage_output(0, total * 0.0625)


def ps6(m):
    _, uv = ps_inputs(m, col=False)
    total = m.const(vec(F, 4), 0.0)
    for i in range(13):                       # sum += Sample(uv + ps_c[i].xy) * ps_c[16 + i];
        total = total + m.sample(0, uv + m.ps_c(i).xy) * m.ps_c(16 + i)
    m.stage_output(0, total)


def ps7(m):
    _, uv = ps_inputs(m, col=False)
    step = m.ps_c(0).xy
    total = m.const(vec(F, 4), 0.0)
    for i in range(16):                       # sum += Sample(uv + ps_c[0].xy * float(i));
        total = total + m.sample(0, uv + step * float(i))
    m.stage_output(0, total * 0.0625)


def ps8(m):
    col, uv = ps_inputs(m)
    c64, c65, c66, c67 = m.ps_c(64), m.ps_c(65), m.ps_c(66), m.ps_c(67)
    w, h, iw, ih = c64.x, c64.y, c65.x, c65.y
    ix = m.floor(uv.x * w)
    iy = m.floor(uv.y * h)
    u0, v0 = ix * iw, iy * ih
    u1, v1 = u0 + iw, v0 + ih
    zero4 = m.const(vec(F, 4), 0.0)

    def sample_clamped(u, v):
        # if (uv.x > ps_c[66].x || uv.y > ps_c[66].y || uv.x < ps_c[67].x || uv.y < ps_c[67].y)
        #   return 0; return tex0.Sample(samp0, uv);   (sampled unconditionally, result selected)
        outside = ((u > c66.x) | (v > c66.y)) | ((u < c67.x) | (v < c67.y))
        return m.select(outside, zero4, m.sample(0, m.make_vec(u, v)))

    c00 = sample_clamped(u0, v0)
    c10 = sample_clamped(u1, v0)
    c01 = sample_clamped(u0, v1)
    c11 = sample_clamped(u1, v1)
    fx = uv.x * w - ix
    fy = uv.y * h - iy
    top = c00 + (c10 - c00) * fx              # lerp(c00, c10, fx)
    bot = c01 + (c11 - c01) * fx              # lerp(c01, c11, fx)
    m.stage_output(0, (top + (bot - top) * fy) * col)


def ps9_10(m, mul_k, add_k):
    col, uv = ps_inputs(m)
    t = m.sample(0, uv)
    mm = t.rgb * col.rgb                      # float3 m = t.rgb * input.col.rgb;
    d = (mm.x + mm.y + mm.z) * add_k          # float d = (m.r + m.g + m.b) * k;
    m.stage_output(0, m.make_vec(mm * mul_k + d, t.a * col.a))


def ps9(m): ps9_10(m, 0.3, 0.495)
def ps10(m): ps9_10(m, 0.2, 0.33)


def ps11(m):
    col, uv = ps_inputs(m)
    t = m.sample(0, uv)
    m.stage_output(0, m.make_vec(col.rgb, t.a * col.a))


def ps12(m):
    col, uv = ps_inputs(m)
    t = m.sample(0, uv)
    c0 = m.ps_c(0)
    inv = 1.0 - c0.a                          # float inv = 1.0 - ps_c[0].a;
    rgb = t.rgb * col.rgb * inv + c0.rgb * c0.a
    m.stage_output(0, m.make_vec(rgb, t.a * col.a))


def bink_ps(m, kr, kcr_r, off_r, kcb_g, kcr_g, off_g, kcb_b, off_b):
    _, uv = ps_inputs(m, col=False)
    y = m.sample(0, uv).x
    cb = m.sample(1, uv).x
    cr = m.sample(2, uv).x
    r = y * kr + cr * kcr_r - off_r
    g = y * kr - cb * kcb_g - cr * kcr_g + off_g
    b = y * kr + cb * kcb_b - off_b
    m.stage_output(0, m.make_vec(r, g, b, 1.0))


def bink_ps0(m):
    bink_ps(m, 1.16438, 1.59603, 0.870788, 0.393316, 0.813391, 0.53058, 2.01624, 1.08089)


def bink_ps1(m):
    bink_ps(m, 1.16438, 1.79265, 0.9691, 0.213238, 0.533004, 0.300347, 2.11242, 1.12898)


def present_vs(m):
    # uint vid : SV_VertexID; float2 uv = float2((vid << 1) & 2, vid & 2);
    vid = m.builtin_input('VertexIndex', U)
    two = m.const(U, 2)
    one = m.const(U, 1)
    ux = m.emit('BitwiseAnd', U, m.emit('ShiftLeftLogical', U, vid, one), two)
    uy = m.emit('BitwiseAnd', U, vid, two)
    uv = m.make_vec(m.emit('ConvertUToF', F, ux), m.emit('ConvertUToF', F, uy))
    # o.pos = float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
    xy = uv * m.const(vec(F, 2), [2.0, -2.0]) + m.const(vec(F, 2), [-1.0, 1.0])
    emit_vertex_outputs(m, m.make_vec(xy, 0.0, 1.0))
    m.stage_output(0, uv)


def present_ps(m):
    uv = m.stage_input(0, vec(F, 2))
    size = m.image_size(0)                    # tex0.GetDimensions(src_w, src_h);
    size_f = m.emit('ConvertUToF', vec(F, 2), size)
    coord = m.emit('ConvertFToS', vec(I, 2), m.floor(uv * size_f))   # int2(floor(uv * size))
    hi = m.emit('ISub', vec(I, 2), m.emit('Bitcast', vec(I, 2), size), m.const(vec(I, 2), 1))
    coord = m.ext('SClamp', vec(I, 2), coord, m.const(vec(I, 2), 0), hi)
    src = m.fetch(0, coord)                   # tex0.Load(int3(coord, 0))

    def lut(channel):
        # ir = clamp(int(floor(src.r * 255.0 + 0.5)), 0, 255); r = tex1.Load(int3(ir, 0, 0)).r;
        idx = m.emit('ConvertFToS', I, m.floor(channel * 255.0 + 0.5))
        idx = m.ext('SClamp', I, idx, m.const(I, 0), m.const(I, 255))
        return m.fetch(1, m.emit('CompositeConstruct', vec(I, 2), idx, m.const(I, 0))).x

    m.stage_output(0, m.make_vec(lut(src.x), lut(src.y), lut(src.z), 1.0))


# (name, entry, stage, builder) in ShaderId order (src/render/seam_sink.h) + the present pass.
CATALOG = [
    ('vs0', 'vs0_main', 'vs', vs0), ('vs1', 'vs1_main', 'vs', vs1),
    ('bink_vs', 'bink_vs_main', 'vs', bink_vs),
    ('ps0', 'ps0_main', 'ps', ps0), ('ps1', 'ps1_main', 'ps', ps1),
    ('ps2', 'ps2_main', 'ps', ps2), ('ps3', 'ps3_main', 'ps', ps3),
    ('ps4', 'ps4_main', 'ps', ps4), ('ps5', 'ps5_main', 'ps', ps5),
    ('ps6', 'ps6_main', 'ps', ps6), ('ps7', 'ps7_main', 'ps', ps7),
    ('ps8', 'ps8_main', 'ps', ps8), ('ps9', 'ps9_main', 'ps', ps9),
    ('ps10', 'ps10_main', 'ps', ps10), ('ps11', 'ps11_main', 'ps', ps11),
    ('ps12', 'ps12_main', 'ps', ps12),
    ('bink_ps0', 'bink_ps0_main', 'ps', bink_ps0), ('bink_ps1', 'bink_ps1_main', 'ps', bink_ps1),
    ('present_vs', 'present_vs_main', 'vs', present_vs),
    ('present_ps', 'present_ps_main', 'ps', present_ps),
]


def build_module(entry, stage, fn):
    m = Module(stage, entry)
    fn(m)
    return m.assemble()


# ---------------------------------------------------------------------------------------------
# Structural + type validator (independent of the builder: it re-derives all types from the words)
# ---------------------------------------------------------------------------------------------
class ValidationError(Exception):
    pass


def validate(words, name='module'):
    def fail(msg):
        raise ValidationError('%s: %s' % (name, msg))

    if len(words) < 6:
        fail('too short')
    if words[0] != MAGIC:
        fail('bad magic')
    if words[1] != VERSION_1_0:
        fail('version must be 1.0')
    bound = words[3]
    if words[4] != 0:
        fail('schema must be 0')
    insts, pos = [], 5
    while pos < len(words):
        wc, op = words[pos] >> 16, words[pos] & 0xFFFF
        if wc == 0 or pos + wc > len(words):
            fail('bad word count at word %d' % pos)
        insts.append((op, words[pos + 1:pos + wc]))
        pos += wc

    defined = {}        # id -> (kind, payload)
    def define(rid, kind, payload=None):
        if rid == 0 or rid >= bound:
            fail('id %d out of bound %d' % (rid, bound))
        if rid in defined:
            fail('id %d defined twice' % rid)
        defined[rid] = (kind, payload)

    def need(rid, what='operand'):
        if rid not in defined:
            fail('%s id %d used before definition' % (what, rid))
        return defined[rid]

    def type_of(rid):
        kind, payload = need(rid)
        if kind == 'const':
            return payload[0]
        if kind not in ('value', 'var'):
            fail('id %d is not a value' % rid)
        return payload

    ty = {}             # type id -> descriptor
    order = [OP['Capability'], OP['ExtInstImport'], OP['MemoryModel'], OP['EntryPoint'],
             OP['ExecutionMode'], OP['Name'], OP['Decorate'], OP['MemberDecorate']]
    caps, entry, decorations, member_dec = set(), None, {}, {}
    in_function, seen_label, seen_return, ended = False, False, False, False
    glsl_ext = None
    phase = 0   # 0 header, 1 globals, 2 function
    var_info = {}
    for op, ops in insts:
        if op == OP['Capability']:
            if phase: fail('capability after header')
            caps.add(ops[0])
        elif op == OP['ExtInstImport']:
            glsl_ext = ops[0]; define(ops[0], 'ext')
        elif op == OP['MemoryModel']:
            if ops != [0, 1]: fail('memory model must be Logical GLSL450')
        elif op == OP['EntryPoint']:
            entry = (ops[0], ops[1], ops[2:])
        elif op == OP['ExecutionMode']:
            if ops[1] != EXEC_ORIGIN_UPPER_LEFT: fail('unexpected execution mode')
        elif op == OP['Name']:
            pass
        elif op == OP['Decorate']:
            decorations.setdefault(ops[0], []).append(ops[1:])
        elif op == OP['MemberDecorate']:
            member_dec.setdefault((ops[0], ops[1]), []).append(ops[2:])
        elif op in (OP['TypeVoid'], OP['TypeBool'], OP['TypeInt'], OP['TypeFloat'],
                    OP['TypeVector'], OP['TypeImage'], OP['TypeSampler'], OP['TypeSampledImage'],
                    OP['TypeArray'], OP['TypeStruct'], OP['TypePointer'], OP['TypeFunction']):
            phase = max(phase, 1)
            if in_function: fail('type inside function')
            rid = ops[0]
            if op == OP['TypeVoid']: d = ('void',)
            elif op == OP['TypeBool']: d = B
            elif op == OP['TypeInt']:
                if ops[1] != 32: fail('only 32-bit ints')
                d = I if ops[2] else U
            elif op == OP['TypeFloat']:
                if ops[1] != 32: fail('only 32-bit floats')
                d = F
            elif op == OP['TypeVector']:
                base = ty[ops[1]] if ops[1] in ty else fail('vector base undefined')
                if base not in (F, I, U, B) or ops[2] not in (2, 3, 4): fail('bad vector type')
                d = ('v', base, ops[2])
            elif op == OP['TypeImage']:
                if ty.get(ops[1]) != F: fail('image sampled type must be float')
                if ops[2:] != [1, 0, 0, 0, 1, 0]: fail('only plain sampled 2D images')
                d = ('img',)
            elif op == OP['TypeSampler']: d = ('samp',)
            elif op == OP['TypeSampledImage']:
                if ty.get(ops[1]) != ('img',): fail('sampled image of non-image')
                d = ('simg',)
            elif op == OP['TypeArray']:
                length = need(ops[2], 'array length')
                if length[0] != 'const': fail('array length must be constant')
                d = ('arr', ty[ops[1]], length[1][1])
            elif op == OP['TypeStruct']:
                d = ('struct',) + tuple(ty[x] for x in ops[1:])
            elif op == OP['TypePointer']:
                d = ('ptr', {0: 'UniformConstant', 1: 'Input', 2: 'Uniform', 3: 'Output'}[ops[1]], ty[ops[2]])
            else:
                if ty.get(ops[1]) != ('void',) or len(ops) != 2: fail('only void() functions')
                d = ('fn',)
            ty[rid] = d
            define(rid, 'type', d)
        elif op in (OP['Constant'], OP['ConstantComposite']):
            phase = max(phase, 1)
            if ops[0] not in ty: fail('constant type undefined')
            t = ty[ops[0]]
            if op == OP['Constant']:
                if t not in (F, I, U) or len(ops) != 3: fail('bad scalar constant')
                value = ops[2]
            else:
                if t[0] != 'v' or len(ops) != 2 + t[2]: fail('bad composite constant arity')
                for c in ops[2:]:
                    if need(c, 'constituent')[0] != 'const' or defined[c][1][0] != t[1]:
                        fail('composite constituent type mismatch')
                value = None
            define(ops[1], 'const', (t, value))
        elif op == OP['Variable']:
            phase = max(phase, 1)
            ptr_t = ty.get(ops[0])
            if not ptr_t or ptr_t[0] != 'ptr': fail('variable type must be a pointer')
            sc = {0: 'UniformConstant', 1: 'Input', 2: 'Uniform', 3: 'Output'}.get(ops[2])
            if sc is None or sc != ptr_t[1]: fail('storage class mismatch')
            define(ops[1], 'var', ptr_t)
            var_info[ops[1]] = (sc, ptr_t[2])
        elif op == OP['Function']:
            in_function = True
            phase = 2
            if ty.get(ops[3]) != ('fn',): fail('function type')
            define(ops[1], 'function')
        elif op == OP['Label']:
            if not in_function or seen_label: fail('exactly one label expected')
            seen_label = True
            define(ops[0], 'label')
        elif op == OP['Return']:
            if not seen_label or seen_return: fail('misplaced return')
            seen_return = True
        elif op == OP['FunctionEnd']:
            if not seen_return: fail('function without return')
            ended = True; in_function = False
        else:
            if not in_function or not seen_label or seen_return:
                fail('instruction %s outside the function body' % OPNAME.get(op, op))
            check_body_op(op, ops, ty, defined, define, need, type_of, var_info, glsl_ext, fail)
    if not ended: fail('missing OpFunctionEnd')
    if entry is None: fail('missing entry point')
    model, fn_id, rest = entry
    nul = [i for i, w in enumerate(rest) if any(((w >> (8 * k)) & 0xFF) == 0 for k in range(4))]
    if not nul: fail('unterminated entry-point name')
    iface = rest[nul[0] + 1:]
    if fn_id not in defined or defined[fn_id][0] != 'function': fail('entry function undefined')
    for rid in iface:
        if rid not in var_info or var_info[rid][0] not in ('Input', 'Output'):
            fail('entry interface id %d is not an Input/Output variable' % rid)
    io_vars = {rid for rid, (sc, _) in var_info.items() if sc in ('Input', 'Output')}
    if io_vars != set(iface): fail('entry interface does not list all Input/Output variables')
    expected_model = MODEL_VERTEX if name.endswith('vs') or '_vs' in name or name.startswith('vs') \
        else MODEL_FRAGMENT
    if model != expected_model: fail('execution model mismatch')
    for rid, (sc, pointee) in var_info.items():
        decs = decorations.get(rid, [])
        has = {d[0]: d[1:] for d in decs}
        if sc in ('Input', 'Output'):
            if DEC['Location'] not in has and DEC['BuiltIn'] not in has:
                fail('interface variable %d lacks Location/BuiltIn' % rid)
            if sc == 'Input' and model == MODEL_VERTEX and DEC['Location'] in has \
                    and pointee not in (vec(F, 4), vec(F, 2)):
                fail('unexpected vertex input type')
        else:
            if DEC['DescriptorSet'] not in has or DEC['Binding'] not in has:
                fail('resource variable %d lacks DescriptorSet/Binding' % rid)
            if has[DEC['DescriptorSet']] != [0]: fail('only descriptor set 0 is allowed')
            if has[DEC['Binding']][0] > 4: fail('binding above 4')
            if sc == 'Uniform':
                if pointee[0] != 'struct': fail('UBO must be a struct')
                struct_id = next(k for k, v in ty.items() if v == pointee)
                if [DEC['Block']] not in decorations[struct_id]: fail('UBO struct missing Block')
                for i in range(len(pointee) - 1):
                    if [DEC['Offset'], 16 * i] not in member_dec.get((struct_id, i), []):
                        fail('UBO member %d offset wrong' % i)
    if CAP_SHADER not in caps: fail('Shader capability required')
    extra = caps - {CAP_SHADER, CAP_IMAGE_QUERY}
    if extra: fail('unexpected capabilities %s' % sorted(extra))
    return True


def check_body_op(op, ops, ty, defined, define, need, type_of, var_info, glsl_ext, fail):
    def result(rtid, rid, t):
        if ty.get(rtid) != t:
            fail('%s result type %s != expected %s' % (OPNAME.get(op, op), ty.get(rtid), t))
        define(rid, 'value', t)

    if op == OP['Load']:
        ptr = need(ops[2], 'pointer')
        if ptr[0] == 'var': pointee = ptr[1][2]
        elif ptr[0] == 'value' and ptr[1][0] == 'ptr': pointee = ptr[1][2]
        else: fail('load from non-pointer')
        result(ops[0], ops[1], pointee)
    elif op == OP['Store']:
        ptr = need(ops[0], 'pointer')
        pointee = ptr[1][2] if ptr[0] == 'var' else fail('store to non-variable')
        if var_info[ops[0]][0] != 'Output': fail('store to non-output')
        if type_of(ops[1]) != pointee: fail('store type mismatch')
    elif op == OP['AccessChain']:
        base = need(ops[2], 'base')
        if base[0] != 'var': fail('access chain base must be a variable')
        sc, cur = var_info[ops[2]]
        for idx in ops[3:]:
            c = need(idx, 'index')
            if c[0] != 'const' or c[1][0] != I: fail('access chain index must be an int constant')
            idx_val = c[1][1]
            if cur[0] == 'struct':
                if idx_val >= len(cur) - 1: fail('struct index out of range')
                cur = cur[1 + idx_val]
            elif cur[0] == 'arr':
                if idx_val >= cur[2]: fail('array index out of range')
                cur = cur[1]
            else: fail('cannot index %s' % (cur,))
        result(ops[0], ops[1], ('ptr', sc, cur))
    elif op in (OP['FAdd'], OP['FSub'], OP['FMul'], OP['FDiv']):
        a, b = type_of(ops[2]), type_of(ops[3])
        if a != b or base_of(a) != F: fail('float arithmetic operand mismatch %s %s' % (a, b))
        result(ops[0], ops[1], a)
    elif op == OP['FNegate']:
        a = type_of(ops[2])
        if base_of(a) != F: fail('FNegate on non-float')
        result(ops[0], ops[1], a)
    elif op == OP['ISub']:
        a, b = type_of(ops[2]), type_of(ops[3])
        if a != b or base_of(a) != I: fail('ISub operand mismatch')
        result(ops[0], ops[1], a)
    elif op in (OP['ShiftLeftLogical'], OP['BitwiseAnd']):
        a, b = type_of(ops[2]), type_of(ops[3])
        if a != b or base_of(a) != U: fail('integer op operand mismatch')
        result(ops[0], ops[1], a)
    elif op == OP['VectorTimesScalar']:
        a, b = type_of(ops[2]), type_of(ops[3])
        if not is_vec(a) or b != F or base_of(a) != F: fail('VectorTimesScalar operands')
        result(ops[0], ops[1], a)
    elif op == OP['Dot']:
        a, b = type_of(ops[2]), type_of(ops[3])
        if a != b or not is_vec(a) or base_of(a) != F: fail('Dot operands')
        result(ops[0], ops[1], F)
    elif op in (OP['FOrdLessThan'], OP['FOrdGreaterThan']):
        a, b = type_of(ops[2]), type_of(ops[3])
        if a != b or a != F: fail('float compare operands')
        result(ops[0], ops[1], B)
    elif op == OP['LogicalOr']:
        if type_of(ops[2]) != B or type_of(ops[3]) != B: fail('LogicalOr operands')
        result(ops[0], ops[1], B)
    elif op == OP['Select']:
        c, a, b = type_of(ops[2]), type_of(ops[3]), type_of(ops[4])
        if a != b: fail('Select arms differ')
        want = vec(B, a[2]) if is_vec(a) else B
        if c != want: fail('Select condition must be %s, got %s' % (want, c))
        result(ops[0], ops[1], a)
    elif op == OP['CompositeConstruct']:
        rt = ty.get(ops[0])
        if not rt or rt[0] != 'v': fail('CompositeConstruct result must be a vector')
        count = 0
        for c in ops[2:]:
            ct = type_of(c)
            if base_of(ct) != rt[1]: fail('CompositeConstruct component base mismatch')
            count += width_of(ct)
        if count != rt[2]: fail('CompositeConstruct component count %d != %d' % (count, rt[2]))
        result(ops[0], ops[1], rt)
    elif op == OP['CompositeExtract']:
        src = type_of(ops[2])
        if not is_vec(src) or len(ops) != 4 or ops[3] >= src[2]: fail('CompositeExtract')
        result(ops[0], ops[1], src[1])
    elif op == OP['VectorShuffle']:
        a, b = type_of(ops[2]), type_of(ops[3])
        if a != b or not is_vec(a): fail('VectorShuffle sources')
        for i in ops[4:]:
            if i >= 2 * a[2]: fail('VectorShuffle index out of range')
        result(ops[0], ops[1], vec(a[1], len(ops) - 4))
    elif op == OP['SampledImage']:
        if type_of(ops[2]) != ('img',) or type_of(ops[3]) != ('samp',): fail('SampledImage operands')
        result(ops[0], ops[1], ('simg',))
    elif op == OP['ImageSampleImplicitLod']:
        if type_of(ops[2]) != ('simg',) or type_of(ops[3]) != vec(F, 2): fail('sample operands')
        if len(ops) != 4: fail('unexpected image operands on sample')
        result(ops[0], ops[1], vec(F, 4))
    elif op == OP['ImageFetch']:
        if type_of(ops[2]) != ('img',): fail('fetch needs a plain image')
        if type_of(ops[3]) != vec(I, 2): fail('fetch coordinate must be int2')
        if ops[4] != IMAGE_OPERAND_LOD or type_of(ops[5]) != I or len(ops) != 6:
            fail('fetch Lod operand')
        result(ops[0], ops[1], vec(F, 4))
    elif op == OP['ImageQuerySizeLod']:
        if type_of(ops[2]) != ('img',) or type_of(ops[3]) != I: fail('size query operands')
        result(ops[0], ops[1], vec(U, 2))
    elif op == OP['ConvertUToF']:
        a = type_of(ops[2])
        if base_of(a) != U: fail('ConvertUToF source')
        result(ops[0], ops[1], vec(F, width_of(a)) if is_vec(a) else F)
    elif op == OP['ConvertFToS']:
        a = type_of(ops[2])
        if base_of(a) != F: fail('ConvertFToS source')
        result(ops[0], ops[1], vec(I, width_of(a)) if is_vec(a) else I)
    elif op == OP['Bitcast']:
        a = type_of(ops[2])
        if not is_vec(a): fail('only vector bitcasts expected')
        result(ops[0], ops[1], vec(I if a[1] == U else U, a[2]))
    elif op == OP['ExtInst']:
        if ops[2] != glsl_ext: fail('ExtInst set')
        inst_no, args = ops[3], [type_of(a) for a in ops[4:]]
        if inst_no in (GLSL['FAbs'], GLSL['Floor']):
            if len(args) != 1 or base_of(args[0]) != F: fail('FAbs/Floor operand')
            result(ops[0], ops[1], args[0])
        elif inst_no == GLSL['FMax']:
            if len(args) != 2 or args[0] != args[1] or base_of(args[0]) != F: fail('FMax operands')
            result(ops[0], ops[1], args[0])
        elif inst_no == GLSL['SClamp']:
            if len(args) != 3 or len(set(args)) != 1 or base_of(args[0]) != I: fail('SClamp operands')
            result(ops[0], ops[1], args[0])
        else:
            fail('unexpected GLSL.std.450 instruction %d' % inst_no)
    else:
        fail('unexpected opcode %s' % OPNAME.get(op, op))


# ---------------------------------------------------------------------------------------------
# HLSL parity check: every entry point of the D3D12 catalog must have a Vulkan twin
# ---------------------------------------------------------------------------------------------
def check_d3d12_entries():
    text = D3D12_HEADER.read_text(encoding='utf-8')
    entries = set(re.findall(r'\b(\w+_main)\s*\(', text))
    entries |= {'present_vs_main', 'present_ps_main'}
    ours = {entry for _, entry, _, _ in CATALOG}
    missing = {e for e in entries if e.endswith('_main')} - ours
    if missing:
        raise ValidationError('D3D12 shader entries without a SPIR-V twin: %s' % sorted(missing))


# ---------------------------------------------------------------------------------------------
# Header generation
# ---------------------------------------------------------------------------------------------
def sha256_words(words):
    return hashlib.sha256(struct.pack('<%dI' % len(words), *words)).hexdigest()


def render_header(modules):
    script_sha = hashlib.sha256(Path(__file__).read_bytes().replace(b'\r\n', b'\n')).hexdigest()
    out = []
    w = out.append
    w('#pragma once')
    w('// T33: embedded SPIR-V 1.0 catalog for the Vulkan native render backend.')
    w('// GENERATED by scripts/compile_vulkan_shaders.py -- do not edit; regenerate with')
    w('//   python scripts/compile_vulkan_shaders.py   (verify: --check)')
    w('// Semantics mirror kHlslShaderSource in src/render/d3d12_shaders.h (18 shaders + PWL present).')
    w('// Descriptor set 0: b0 = DrawUniforms (1280 B), 1..3 = tex0..tex2 (sampled image), 4 = sampler.')
    w('// Vertex inputs follow HostVertex: loc0 pos float4, loc1 col float4, loc2 uv float2.')
    w('// No Windows.h, Vulkan or D3D12 headers: usable from unit tests on every platform.')
    w('')
    w('#include "seam_sink.h"')
    w('')
    w('#include <cstddef>')
    w('#include <cstdint>')
    w('')
    w('namespace pvz::render::vulkan {')
    w('')
    w('inline constexpr const char* kSpirvGeneratorSha256 =')
    w('    "%s";' % script_sha)
    w('')
    for name, entry, stage, words in modules:
        w('inline constexpr uint32_t kSpirv_%s[%d] = {  // sha256 %s' %
          (name, len(words), sha256_words(words)))
        for i in range(0, len(words), 8):
            w('    ' + ', '.join('0x%08X' % x for x in words[i:i + 8]) + ',')
        w('};')
        w('')
    w('struct SpirvModule {')
    w('  const char* name;')
    w('  const char* entry;  // OpEntryPoint name (pName of VkPipelineShaderStageCreateInfo)')
    w('  bool vertex;')
    w('  const uint32_t* words;')
    w('  size_t word_count;')
    w('  const char* sha256;  // SHA-256 of the little-endian word stream')
    w('};')
    w('')
    w('// Indices 0..17 follow ShaderId order (vs0, vs1, bink_vs, ps0..ps12, bink_ps0, bink_ps1);')
    w('// 18 = present_vs, 19 = present_ps.')
    w('inline constexpr size_t kSpirvModuleCount = %d;' % len(modules))
    w('inline constexpr size_t kSpirvPresentVsIndex = 18;')
    w('inline constexpr size_t kSpirvPresentPsIndex = 19;')
    w('inline constexpr SpirvModule kSpirvModules[kSpirvModuleCount] = {')
    for name, entry, stage, words in modules:
        w('    {"%s", "%s", %s, kSpirv_%s, sizeof(kSpirv_%s) / sizeof(uint32_t), "%s"},' %
          (name, entry, 'true' if stage == 'vs' else 'false', name, name, sha256_words(words)))
    w('};')
    w('')
    w('static_assert(static_cast<unsigned>(ShaderId::kBinkPs1) == 18, "ShaderId catalog order");')
    w('')
    w('// ShaderId::kVs0..kBinkPs1 -> module (nullptr for kUnknown / out of range).')
    w('inline const SpirvModule* FindSpirvModule(ShaderId id) {')
    w('  const unsigned v = static_cast<unsigned>(id);')
    w('  return (v >= 1 && v <= 18) ? &kSpirvModules[v - 1] : nullptr;')
    w('}')
    w('')
    w('}  // namespace pvz::render::vulkan')
    return '\n'.join(out) + '\n'


def generate():
    check_d3d12_entries()
    modules = []
    for name, entry, stage, fn in CATALOG:
        words = build_module(entry, stage, fn)
        validate(words, name)
        modules.append((name, entry, stage, words))
    return modules


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--check', action='store_true', help='compare with the committed header')
    ap.add_argument('--dump', metavar='DIR', help='write <name>.spv files')
    args = ap.parse_args()
    try:
        modules = generate()
    except ValidationError as e:
        print('VALIDATION FAILED:', e, file=sys.stderr)
        return 1
    text = render_header(modules)
    if args.dump:
        d = Path(args.dump)
        d.mkdir(parents=True, exist_ok=True)
        for name, _, _, words in modules:
            (d / (name + '.spv')).write_bytes(struct.pack('<%dI' % len(words), *words))
        print('wrote %d .spv files to %s' % (len(modules), d))
    if args.check:
        # Compare ignoring CRLF/LF differences introduced by git autocrlf.
        disk = HEADER_PATH.read_bytes().replace(b'\r\n', b'\n') if HEADER_PATH.exists() else b''
        if disk != text.encode('utf-8'):
            print('MISMATCH: %s is stale; run scripts/compile_vulkan_shaders.py' % HEADER_PATH,
                  file=sys.stderr)
            return 1
        print('OK: %d modules valid, %s up to date' % (len(modules), HEADER_PATH.name))
        return 0
    HEADER_PATH.write_text(text, encoding='utf-8', newline='\n')
    for name, _, _, words in modules:
        print('%-10s %4d words  sha256 %s' % (name, len(words), sha256_words(words)[:16]))
    print('wrote', HEADER_PATH)
    return 0


if __name__ == '__main__':
    sys.exit(main())
