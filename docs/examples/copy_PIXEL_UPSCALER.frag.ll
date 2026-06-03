; ModuleID = '/tmp/air_ll/bc/copy_PIXEL_UPSCALER.frag/fragmentMain.air'
source_filename = "fragmentMain"
target datalayout = "e-p:64:64:64-i1:8:8-i8:8:8-i16:16:16-i32:32:32-i64:64:64-f32:32:32-f64:64:64-v16:16:16-v24:32:32-v32:32:32-v48:64:64-v64:64:64-v96:128:128-v128:128:128-v192:256:256-v256:256:256-v512:512:512-v1024:1024:1024-n8:16:32"
target triple = "air64-apple-macosx10.13.0"

%struct.Cbuffer_1 = type { <4 x float> }

; Function Attrs: convergent nounwind
define <{ <4 x float> }> @fragmentMain(<4 x float> %0, <2 x float> %1, ptr addrspace(2) nocapture readonly dereferenceable(16) %2, ptr addrspace(1) %3, ptr addrspace(2) nocapture readonly %4) local_unnamed_addr #0 {
  %6 = extractelement <2 x float> %1, i64 1
  %7 = fsub fast float 1.000000e+00, %6
  %8 = insertelement <2 x float> %1, float %7, i64 1
  %9 = tail call i32 @air.get_width_texture_2d(ptr addrspace(1) nocapture readonly %3, i32 0) #4, !alias.scope !19, !noalias !22
  %10 = tail call fast float @air.convert.f.f32.u.i32(i32 %9) #1
  %11 = insertelement <2 x float> undef, float %10, i64 0
  %12 = tail call i32 @air.get_height_texture_2d(ptr addrspace(1) nocapture readonly %3, i32 0) #4, !alias.scope !19, !noalias !22
  %13 = tail call fast float @air.convert.f.f32.u.i32(i32 %12) #1
  %14 = insertelement <2 x float> %11, float %13, i64 1
  %15 = fmul fast <2 x float> %14, %8
  %16 = fadd fast <2 x float> %15, splat (float 5.000000e-01)
  %17 = tail call fast <2 x float> @air.fast_floor.v2f32(<2 x float> %16) #1
  %18 = fsub fast <2 x float> %15, %17
  %19 = tail call fast <2 x float> @air.fwidth.v2f32(<2 x float> %15) #3
  %20 = fdiv fast <2 x float> %18, %19
  %21 = fadd fast <2 x float> %20, %17
  %22 = fadd fast <2 x float> %17, splat (float -5.000000e-01)
  %23 = fadd fast <2 x float> %17, splat (float 5.000000e-01)
  %24 = tail call fast <2 x float> @air.fast_clamp.v2f32(<2 x float> %21, <2 x float> %22, <2 x float> %23) #1
  %25 = fdiv fast <2 x float> %24, %14
  %26 = tail call fast <4 x float> @air.sample_texture_2d.v4f32(ptr addrspace(1) nocapture readonly %3, ptr addrspace(2) nocapture readonly %4, <2 x float> %25, i1 true, <2 x i32> zeroinitializer, i1 false, float 0.000000e+00, i32 0) #2, !alias.scope !24
  %27 = extractelement <4 x float> %26, i64 0
  %28 = getelementptr inbounds %struct.Cbuffer_1, ptr addrspace(2) %2, i64 0, i32 0
  %29 = load <4 x float>, ptr addrspace(2) %28, align 16
  %30 = extractelement <4 x float> %29, i64 0
  %31 = tail call fast float @air.fast_pow.f32(float %27, float %30) #1
  %32 = extractelement <4 x float> %26, i64 1
  %33 = tail call fast float @air.fast_pow.f32(float %32, float %30) #1
  %34 = extractelement <4 x float> %26, i64 2
  %35 = tail call fast float @air.fast_pow.f32(float %34, float %30) #1
  %36 = insertelement <4 x float> <float undef, float undef, float undef, float 1.000000e+00>, float %31, i64 0
  %37 = insertelement <4 x float> %36, float %33, i64 1
  %38 = insertelement <4 x float> %37, float %35, i64 2
  %39 = insertvalue <{ <4 x float> }> undef, <4 x float> %38, 0
  ret <{ <4 x float> }> %39
}

; Function Attrs: nounwind memory(none)
declare float @air.fast_pow.f32(float, float) local_unnamed_addr #1

; Function Attrs: convergent nounwind memory(argmem: read)
declare <4 x float> @air.sample_texture_2d.v4f32(ptr addrspace(1) nocapture readonly, ptr addrspace(2) nocapture readonly, <2 x float>, i1, <2 x i32>, i1, float, i32) local_unnamed_addr #2

; Function Attrs: nounwind memory(none)
declare <2 x float> @air.fast_clamp.v2f32(<2 x float>, <2 x float>, <2 x float>) local_unnamed_addr #1

; Function Attrs: convergent nounwind
declare <2 x float> @air.fwidth.v2f32(<2 x float>) local_unnamed_addr #3

; Function Attrs: nounwind memory(none)
declare <2 x float> @air.fast_floor.v2f32(<2 x float>) local_unnamed_addr #1

; Function Attrs: nounwind memory(none)
declare float @air.convert.f.f32.u.i32(i32) local_unnamed_addr #1

; Function Attrs: nounwind memory(argmem: read)
declare i32 @air.get_height_texture_2d(ptr addrspace(1) nocapture readonly, i32) local_unnamed_addr #4

; Function Attrs: nounwind memory(argmem: read)
declare i32 @air.get_width_texture_2d(ptr addrspace(1) nocapture readonly, i32) local_unnamed_addr #4

attributes #0 = { convergent nounwind "approx-func-fp-math"="true" "frame-pointer"="all" "min-legal-vector-width"="128" "no-builtins" "no-infs-fp-math"="true" "no-nans-fp-math"="true" "no-signed-zeros-fp-math"="true" "no-trapping-math"="true" "stack-protector-buffer-size"="8" "unsafe-fp-math"="true" }
attributes #1 = { nounwind memory(none) }
attributes #2 = { convergent nounwind memory(argmem: read) }
attributes #3 = { convergent nounwind }
attributes #4 = { nounwind memory(argmem: read) }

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
!19 = !{!20}
!20 = distinct !{!20, !21, !"air-alias-scope-textures"}
!21 = distinct !{!21, !"air-alias-scopes(fragmentMain)"}
!22 = !{!23}
!23 = distinct !{!23, !21, !"air-alias-scope-samplers"}
!24 = !{!20, !23}
