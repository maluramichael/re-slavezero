// The Direct3D 9 pixel shader of Renderer::gamma(): every channel of the frame through a ramp of 256 x 1 texels.
// Compiled ahead of time, so the program needs no shader compiler on Windows XP:
//   fxc /T ps_2_0 /Fh, without the constant table.
//   sampler frame : register(s0);
//   sampler ramp : register(s1);
//   float4 main(float2 at : TEXCOORD0) : COLOR {
//       float3 c = tex2D(frame, at).rgb * (255.0 / 256) + 0.5 / 256;
//       return float4(tex2D(ramp, c.r).r, tex2D(ramp, c.g).g, tex2D(ramp, c.b).b, 1);
//   }
#pragma once

namespace sz {

inline constexpr unsigned long kGammaShader[] = {
    0xFFFF0200, 0x05000051, 0xA00F0000, 0x3F7F0000, 0x3B000000, 0x3F800000, 0x00000000, 0x0200001F, 0x80000000,
    0xB0030000, 0x0200001F, 0x90000000, 0xA00F0800, 0x0200001F, 0x90000000, 0xA00F0801, 0x03000042, 0x800F0000,
    0xB0E40000, 0xA0E40800, 0x04000004, 0x80070000, 0x80E40000, 0xA0000000, 0xA0550000, 0x02000001, 0x80030001,
    0x80000000, 0x02000001, 0x80030000, 0x80550000, 0x02000001, 0x80030002, 0x80AA0000, 0x03000042, 0x800F0001,
    0x80E40001, 0xA0E40801, 0x03000042, 0x800F0002, 0x80E40002, 0xA0E40801, 0x03000042, 0x800F0000, 0x80E40000,
    0xA0E40801, 0x02000001, 0x80010000, 0x80000001, 0x02000001, 0x80040000, 0x80AA0002, 0x02000001, 0x80080000,
    0xA0AA0000, 0x02000001, 0x800F0800, 0x80E40000, 0x0000FFFF};

}  // namespace sz
