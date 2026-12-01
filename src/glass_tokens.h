// Ray-traced reflections on building glass: the forward pixel shaders of
// gta_glass.fxc, gta_glass_reflect.fxc and gta_glass_normal_spec_reflect.fxc
// that sample the environment map (pixel shaders 1, 9, 10 and 11: the lit
// techniques) blend reflections they trace themselves over that sample
// (x86recomp's gfx::RayForwardReflection: the read of the sampler this
// patch adds becomes a ray query), as vehicle glass does
// (vehglass_tokens.h). Used by shadows_lights.cpp (the game's shader hooks).
//
// The vanilla shaders compute the environment term as (gta_glass_reflect
// win32_30 pixel shader 1; the others name other registers):
//   add r1.xyz, c2.w, v1         N (TEXCOORD1)
//   nrm r2.xyz, r1
//   add r1.xyz, c2.w, v2         V, toward the eye (TEXCOORD3)
//   nrm r3.xyz, r1
//   dp3 r1.x, -V, N
//   add r1.x, r1.x, r1.x
//   mad r1.xyz, N, -r1.x, -V     R = 2 (N.V) N - V
//   add r3.xyz, R, c2.w          the map's coordinate from it:
//   dp3 r1.w, r3, r3
//   rsq r1.w, r1.w
//   mad r3.xy, r3.xz, r1.w, -c2.y
//   mul r3.xy, r3, c0.x
//   texld r3, r3, s1             the environment map (EnvironmentSampler)
//   mul r3.xyz, r3, c72.x        times the reflectivity
//   mul r3.xyz, r3, c73.x
// PatchGlassLookup adds, after the texld (D its destination, T a temp the
// shader leaves unused):
//   texld T, R.xyzz, s3          the traced reflection along R (a ray query
//                                from the world position, TEXCOORD6)
//   lrp D.xyz, T.w, T, D         its colour where a ray hit (a 1)
// and dcl_2d s3 with the other declarations. Where nothing was hit (a 0)
// the shader computes what it did; the game's reflectivity still weighs
// the traced light as the map's.
//
// Found by what does not depend on register allocation: the one read of
// the sampler the CTAB names EnvironmentSampler, a texld after the
// reflection's "mad R.xyz, N, -s, -V" within the 10 instructions before it
// (R a temp left as it is up to the read; gta_glass_normal_spec_reflect
// makes the coordinate in another temp than the others), in a shader whose
// CTAB names the lighting the consumer reads and that declares TEXCOORD6. Vehicle glass reads its map with a texldl and is
// left to vehglass_tokens.h.

#pragma once

#include <cstddef>
#include <cstdint>
#include <iterator>
#include <vector>

#include "runtime/gfx/device.h"
#include "shader_ctab.h"
#include "vehglass_tokens.h"

namespace gtaiv_glass {

inline constexpr uint32_t kSampler = 3;
// The lighting as vehicle glass lights it (vehglass_tokens.h): the sun's
// wrapped diffuse and the hemisphere ambient; the map's sample is not
// scaled by 10 here.
inline constexpr float kDiffuseWrap = gtaiv_vehglass::kDiffuseWrap;
inline constexpr float kMaxDistance = gtaiv_vehglass::kMaxDistance;
// The world position's input: TEXCOORD6.
inline constexpr uint32_t kTexcoord = 5, kOriginIndex = 6;

struct Ctab {
  int env = -1, light = -1, colour = -1, ambient0 = -1, ambient1 = -1, origin = -1;
};

inline bool ReadCtab(const std::vector<uint32_t>& t, Ctab* c) {
  using gtaiv_shader::CtabRegister, gtaiv_shader::kSamplerSet, gtaiv_shader::kFloatSet;
  using namespace gtaiv_vehglass::detail;
  c->env = CtabRegister(t, "EnvironmentSampler", kSamplerSet);
  c->light = CtabRegister(t, "gDirectionalLight", kFloatSet);
  c->colour = CtabRegister(t, "gDirectionalColour", kFloatSet);
  c->ambient0 = CtabRegister(t, "gLightAmbient0", kFloatSet);
  c->ambient1 = CtabRegister(t, "gLightAmbient1", kFloatSet);
  c->origin = -1;
  std::vector<size_t> at;
  if (!Instructions(t, &at)) return false;
  for (size_t i : at) {
    if (Op(t[i]) != kDcl || Len(t[i]) != 2 || RegType(t[i + 2]) != 1) continue;
    const uint32_t u = t[i + 1];
    if ((u & 0x1F) == kTexcoord && ((u >> 16) & 0xF) == kOriginIndex && (Mask(t[i + 2]) & 7) == 7)
      c->origin = int(Num(t[i + 2]));
  }
  return c->env >= 0 && c->light >= 0 && c->colour >= 0 && c->ambient0 >= 0 && c->ambient1 >= 0 && c->origin >= 0;
}

namespace detail {

struct Anchor {
  size_t after_read = 0;  // the first token after the texld
  uint32_t dest = 0;      // D
  uint32_t dir = 0;       // R (a temp, xyz)
  uint32_t temp = 0;      // T
  size_t last_dcl = 0;
};

inline bool Find(const std::vector<uint32_t>& t, Anchor* a) {
  using namespace gtaiv_vehglass::detail;
  if (t.size() < 2 || t[0] != 0xFFFF0300u) return false;
  Ctab ctab;
  if (!ReadCtab(t, &ctab)) return false;
  std::vector<size_t> at;
  if (!Instructions(t, &at)) return false;
  size_t found = 0, k_found = 0;
  uint32_t temps = 0;
  for (size_t k = 0; k < at.size(); k++) {
    const size_t i = at[k];
    const uint32_t op = Op(t[i]);
    if (op == kDcl) a->last_dcl = i + 1 + Len(t[i]);
    if (op != kDef && op != kDefi && op != kDefb)
      for (size_t n = 1; n <= Len(t[i]) && i + n < t.size(); n++) {
        if (op == kDcl && n == 1) continue;
        const uint32_t r = t[i + n];
        if (IsTemp(r)) temps = Num(r) + 1 > temps ? Num(r) + 1 : temps;
        if (IsSampler(r, kSampler)) return false;
      }
    if (IsRead(op) && Len(t[i]) >= 3 && IsSampler(t[i + 3], uint32_t(ctab.env))) {
      if (op != kTexld) return false;
      found++;
      k_found = k;
    }
  }
  if (found != 1 || !a->last_dcl || temps >= 32) return false;
  const size_t i = at[k_found];
  const uint32_t d = t[i + 1], x = t[i + 2];
  if (!IsTemp(d) || Mask(d) != 0xF || DstModifier(d) != 0 || !IsTemp(x)) return false;
  // Back to "mad R.xyz, N, -s, -V" (the reflection), R untouched since.
  bool ok = false;
  uint32_t r = 0;
  for (size_t back = 1; back <= 10 && back <= k_found; back++) {
    const size_t j = at[k_found - back];
    if (t[j] == 0x04000004u && IsTemp(t[j + 1]) && Mask(t[j + 1]) == 7 && DstModifier(t[j + 1]) == 0 &&
        SrcModifier(t[j + 3]) == 1 && SrcModifier(t[j + 4]) == 1 && IsTemp(t[j + 2]) && IsTemp(t[j + 4])) {
      r = Num(t[j + 1]);
      ok = r != Num(d);
      for (size_t b2 = back - 1; ok && b2 >= 1; b2--) {  // nothing writes R.xyz between
        const size_t m = at[k_found - b2];
        if (Len(t[m]) >= 1 && IsTemp(t[m + 1]) && Num(t[m + 1]) == r && (Mask(t[m + 1]) & 7) != 0) ok = false;
      }
      break;
    }
  }
  if (!ok) return false;
  a->after_read = i + 1 + Len(t[i]);
  a->dest = Num(d);
  a->dir = r;
  a->temp = temps;
  return a->last_dcl <= i;
}

}  // namespace detail

inline bool PatchGlassLookup(std::vector<uint32_t>& t) {
  using namespace gtaiv_vehglass::detail;
  detail::Anchor a;
  if (!detail::Find(t, &a)) return false;
  const uint32_t T = a.temp;
  const uint32_t blend[] = {
      0x03000042u, TempDst(T, 0xF), Temp(a.dir, 0xA4), 0xA0E40800u | kSampler,                 // texld T, R.xyzz, s3
      0x04000012u, TempDst(a.dest, 0x7), Temp(T, 0xFF), Temp(T, 0xE4), Temp(a.dest, 0xE4),  // lrp D.xyz, T.w, T, D
  };
  t.insert(t.begin() + std::ptrdiff_t(a.after_read), std::begin(blend), std::end(blend));
  const uint32_t dcl[] = {0x0200001Fu, 0x90000000u, 0xA00F0800u | kSampler};  // dcl_2d s3
  t.insert(t.begin() + std::ptrdiff_t(a.last_dcl), std::begin(dcl), std::end(dcl));
  return true;
}

// Whether `t` is a shader PatchGlassLookup made: the CTAB's
// EnvironmentSampler read by one texld, followed at once by the one read of
// s3, s3 declared 2D.
inline bool IsPatchedGlassShader(const std::vector<uint32_t>& t) {
  using namespace gtaiv_vehglass::detail;
  if (t.size() < 2 || t[0] != 0xFFFF0300u) return false;
  Ctab ctab;
  if (!ReadCtab(t, &ctab)) return false;
  std::vector<size_t> at;
  if (!Instructions(t, &at)) return false;
  size_t reads = 0, after = 0, dcls = 0, env = SIZE_MAX;
  for (size_t k = 0; k < at.size(); k++) {
    const size_t i = at[k];
    if (Op(t[i]) == kDcl && Len(t[i]) == 2 && t[i + 1] == 0x90000000u && IsSampler(t[i + 2], kSampler)) dcls++;
    if (Op(t[i]) == kTexld && Len(t[i]) == 3 && IsSampler(t[i + 3], uint32_t(ctab.env))) env = k;
    if (IsRead(Op(t[i])) && Len(t[i]) >= 3 && IsSampler(t[i + 3], kSampler)) {
      reads++;
      if (Op(t[i]) == kTexld && env != SIZE_MAX && k == env + 1) after++;
    }
  }
  return reads == 1 && after == 1 && dcls == 1;
}

// The consumer's answer for a shader PatchGlassLookup made: s3's reads
// become the ray query from the world position (TEXCOORD6's register), the
// hits lit by the sun and the ambient (the CTAB's names). False for any
// other shader.
inline bool GlassConsumer(const std::vector<uint32_t>& t, recomp::gfx::RayForwardReflection* out) {
  Ctab c;
  if (!IsPatchedGlassShader(t) || !ReadCtab(t, &c)) return false;
  recomp::gfx::RayForwardReflection r;
  r.sampler = kSampler;
  r.origin_input = uint32_t(c.origin);
  r.light_register = uint32_t(c.light);
  r.toward_light = false;
  r.colour_register = uint32_t(c.colour);
  r.ambient_registers[0] = uint32_t(c.ambient0);
  r.ambient_registers[1] = uint32_t(c.ambient1);
  r.up[0] = 0, r.up[1] = 0, r.up[2] = 1;
  r.diffuse_wrap = kDiffuseWrap;
  r.output_scale = 1.0f;
  r.max_distance = kMaxDistance;
  *out = r;
  return true;
}

}  // namespace gtaiv_glass
