; ModuleID = '/tmp/air_ll/bc/copy_CONVERT_HDR.frag/fragmentMain.air'
source_filename = "fragmentMain"
target datalayout = "e-p:64:64:64-i1:8:8-i8:8:8-i16:16:16-i32:32:32-i64:64:64-f32:32:32-f64:64:64-v16:16:16-v24:32:32-v32:32:32-v48:64:64-v64:64:64-v96:128:128-v128:128:128-v192:256:256-v256:256:256-v512:512:512-v1024:1024:1024-n8:16:32"
target triple = "air64-apple-macosx10.13.0"

%struct.Cbuffer_1 = type { <4 x float> }

; Function Attrs: convergent nounwind memory(argmem: read)
define <{ <4 x float> }> @fragmentMain(<4 x float> %0, <2 x float> %1, ptr addrspace(2) nocapture readonly dereferenceable(16) %2, ptr addrspace(1) nocapture readonly %3, ptr addrspace(2) nocapture readonly %4) local_unnamed_addr #0 {
  %6 = extractelement <2 x float> %1, i64 1
  %7 = fsub fast float 1.000000e+00, %6
  %8 = insertelement <2 x float> %1, float %7, i64 1
  %9 = tail call fast <4 x float> @air.sample_texture_2d.v4f32(ptr addrspace(1) nocapture readonly %3, ptr addrspace(2) nocapture readonly %4, <2 x float> %8, i1 true, <2 x i32> zeroinitializer, i1 false, float 0.000000e+00, i32 0) #2, !alias.scope !19
  %10 = shufflevector <4 x float> %9, <4 x float> undef, <3 x i32> <i32 0, i32 1, i32 2>
  %11 = tail call fast <3 x float> @air.fast_pow.v3f32(<3 x float> %10, <3 x float> splat (float 0x40019999A0000000)) #1
  %12 = extractelement <3 x float> %11, i64 0
  %13 = tail call fast float @air.dot.v3f32(<3 x float> <float 0x3FF3995980000000, float 0xBFCCCAC240000000, float 0xBEC421F600000000>, <3 x float> %11) #1
  %14 = getelementptr inbounds %struct.Cbuffer_1, ptr addrspace(2) %2, i64 0, i32 0
  %15 = load <4 x float>, ptr addrspace(2) %14, align 16
  %16 = extractelement <4 x float> %15, i64 2
  %17 = tail call fast float @air.mix.f32(float %12, float %13, float %16) #1
  %18 = insertelement <3 x float> undef, float %17, i64 0
  %19 = extractelement <3 x float> %11, i64 1
  %20 = tail call fast float @air.dot.v3f32(<3 x float> <float 0xBFA58859E0000000, float 0x3FF0AC4360000000, float 0x3EB5CF7520000000>, <3 x float> %11) #1
  %21 = tail call fast float @air.mix.f32(float %19, float %20, float %16) #1
  %22 = insertelement <3 x float> %18, float %21, i64 1
  %23 = extractelement <3 x float> %11, i64 2
  %24 = tail call fast float @air.dot.v3f32(<3 x float> <float 0xBF941BF520000000, float 0xBFB4218740000000, float 0x3FF1928700000000>, <3 x float> %11) #1
  %25 = tail call fast float @air.mix.f32(float %23, float %24, float %16) #1
  %26 = insertelement <3 x float> %22, float %25, i64 2
  %27 = extractelement <4 x float> %15, i64 1
  %28 = fmul fast float %27, 0x3F899999A0000000
  %29 = insertelement <3 x float> undef, float %28, i64 0
  %30 = shufflevector <3 x float> %29, <3 x float> undef, <3 x i32> zeroinitializer
  %31 = fmul fast <3 x float> %26, %30
  %32 = shufflevector <3 x float> %31, <3 x float> undef, <4 x i32> <i32 0, i32 1, i32 2, i32 poison>
  %33 = insertelement <4 x float> %32, float 1.000000e+00, i64 3
  %34 = insertvalue <{ <4 x float> }> undef, <4 x float> %33, 0
  ret <{ <4 x float> }> %34
}

; Function Attrs: nounwind memory(none)
declare float @air.mix.f32(float, float, float) local_unnamed_addr #1

; Function Attrs: nounwind memory(none)
declare float @air.dot.v3f32(<3 x float>, <3 x float>) local_unnamed_addr #1

; Function Attrs: nounwind memory(none)
declare <3 x float> @air.fast_pow.v3f32(<3 x float>, <3 x float>) local_unnamed_addr #1

; Function Attrs: convergent nounwind memory(argmem: read)
declare <4 x float> @air.sample_texture_2d.v4f32(ptr addrspace(1) nocapture readonly, ptr addrspace(2) nocapture readonly, <2 x float>, i1, <2 x i32>, i1, float, i32) local_unnamed_addr #2

attributes #0 = { convergent nounwind memory(argmem: read) "approx-func-fp-math"="true" "frame-pointer"="all" "min-legal-vector-width"="128" "no-builtins" "no-infs-fp-math"="true" "no-nans-fp-math"="true" "no-signed-zeros-fp-math"="true" "no-trapping-math"="true" "stack-protector-buffer-size"="8" "unsafe-fp-math"="true" }
attributes #1 = { nounwind memory(none) }
attributes #2 = { convergent nounwind memory(argmem: read) }

!llvm.module.flags = !{!0, !1, !2}
!llvm.ident = !{!3}
!air.version = !{!4}
!air.language_version = !{!5}
!air.compile_options = !{!6, !7, !8}
!air.fragment = !{!9}

!0 = !{i32 1, !"Dwarf Version", i32 4}
!1 = !{i32 2, !"Debug Info Version", i32 3}
!2 = !{i32 1, !"wchar_size", i32 4}
!3 = !{!"Apple metal version 32023.101 (metalfe-32023.101)"}
!4 = !{i32 2, i32 0, i32 0}
!5 = !{!"Metal", i32 2, i32 0, i32 0}
!6 = !{!"air.compile.denorms_disable"}
!7 = !{!"air.compile.fast_math_enable"}
!8 = !{!"air.compile.framebuffer_fetch_disable"}
!9 = !{ptr @fragmentMain, !10, !12}
!10 = !{!11}
!11 = !{!"air.render_target", i32 0, i32 0, !"air.arg_type_name", !"float4", !"air.arg_name", !"color"}
!12 = !{!13, !14, !15, !17, !18}
!13 = !{i32 0, !"air.position", !"air.center", !"air.no_perspective", !"air.arg_type_name", !"float4", !"air.arg_name", !"pos"}
!14 = !{i32 1, !"air.fragment_input", !"user(TEXCOORD0)", !"air.center", !"air.perspective", !"air.arg_type_name", !"float2", !"air.arg_name", !"uv"}
!15 = !{i32 2, !"air.buffer", !"air.buffer_size", i32 16, !"air.location_index", i32 1, i32 1, !"air.read", !"air.struct_type_info", !16, !"air.arg_type_size", i32 16, !"air.arg_type_align_size", i32 16, !"air.arg_type_name", !"Cbuffer_1", !"air.arg_name", !"g_cbuffer_1"}
!16 = !{i32 0, i32 16, i32 0, !"float4", !"g_gamma"}
!17 = !{i32 3, !"air.texture", !"air.location_index", i32 0, i32 1, !"air.sample", !"air.arg_type_name", !"texture2d<float, sample>", !"air.arg_name", !"g_tex_view"}
!18 = !{i32 4, !"air.sampler", !"air.location_index", i32 0, i32 1, !"air.arg_type_name", !"sampler", !"air.arg_name", !"g_tex_sampler"}
!19 = !{!20, !22}
!20 = distinct !{!20, !21, !"air-alias-scope-textures"}
!21 = distinct !{!21, !"air-alias-scopes(fragmentMain)"}
!22 = distinct !{!22, !21, !"air-alias-scope-samplers"}
