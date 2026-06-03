; ModuleID = '/tmp/air_ll/bc/ui_SDF.frag/fragmentMain.air'
source_filename = "fragmentMain"
target datalayout = "e-p:64:64:64-i1:8:8-i8:8:8-i16:16:16-i32:32:32-i64:64:64-f32:32:32-f64:64:64-v16:16:16-v24:32:32-v32:32:32-v48:64:64-v64:64:64-v96:128:128-v128:128:128-v192:256:256-v256:256:256-v512:512:512-v1024:1024:1024-n8:16:32"
target triple = "air64-apple-macosx10.13.0"

; Function Attrs: convergent nounwind
define <{ <4 x float> }> @fragmentMain(<4 x float> %0, <2 x float> %1, <4 x float> %2, ptr addrspace(1) nocapture readonly %3, ptr addrspace(2) nocapture readonly %4) local_unnamed_addr #0 {
  %6 = tail call fast <4 x float> @air.sample_texture_2d.v4f32(ptr addrspace(1) nocapture readonly %3, ptr addrspace(2) nocapture readonly %4, <2 x float> %1, i1 true, <2 x i32> zeroinitializer, i1 false, float 0.000000e+00, i32 0) #3, !alias.scope !18
  %7 = extractelement <4 x float> %6, i64 0
  %8 = tail call fast float @air.fwidth.f32(float %7) #2
  %9 = fmul fast float %8, 5.000000e-01
  %10 = fadd fast float %7, -5.000000e-01
  %11 = fadd fast float %10, %9
  %12 = fdiv fast float %11, %8
  %13 = tail call fast float @air.fast_clamp.f32(float %12, float 0.000000e+00, float 1.000000e+00) #1
  %14 = fmul fast float %13, 2.000000e+00
  %15 = fsub fast float 3.000000e+00, %14
  %16 = extractelement <4 x float> %2, i64 3
  %17 = fmul fast float %13, %13
  %18 = fmul fast float %17, %16
  %19 = fmul fast float %18, %15
  %20 = insertelement <4 x float> %2, float %19, i64 3
  %21 = insertvalue <{ <4 x float> }> undef, <4 x float> %20, 0
  ret <{ <4 x float> }> %21
}

; Function Attrs: nounwind memory(none)
declare float @air.fast_clamp.f32(float, float, float) local_unnamed_addr #1

; Function Attrs: convergent nounwind
declare float @air.fwidth.f32(float) local_unnamed_addr #2

; Function Attrs: convergent nounwind memory(argmem: read)
declare <4 x float> @air.sample_texture_2d.v4f32(ptr addrspace(1) nocapture readonly, ptr addrspace(2) nocapture readonly, <2 x float>, i1, <2 x i32>, i1, float, i32) local_unnamed_addr #3

attributes #0 = { convergent nounwind "approx-func-fp-math"="true" "frame-pointer"="all" "min-legal-vector-width"="128" "no-builtins" "no-infs-fp-math"="true" "no-nans-fp-math"="true" "no-signed-zeros-fp-math"="true" "no-trapping-math"="true" "stack-protector-buffer-size"="8" "unsafe-fp-math"="true" }
attributes #1 = { nounwind memory(none) }
attributes #2 = { convergent nounwind }
attributes #3 = { convergent nounwind memory(argmem: read) }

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
!12 = !{!13, !14, !15, !16, !17}
!13 = !{i32 0, !"air.position", !"air.center", !"air.no_perspective", !"air.arg_type_name", !"float4", !"air.arg_name", !"pos"}
!14 = !{i32 1, !"air.fragment_input", !"user(TEXCOORD0)", !"air.center", !"air.perspective", !"air.arg_type_name", !"float2", !"air.arg_name", !"uv"}
!15 = !{i32 2, !"air.fragment_input", !"user(TEXCOORD1)", !"air.center", !"air.perspective", !"air.arg_type_name", !"float4", !"air.arg_name", !"color"}
!16 = !{i32 3, !"air.texture", !"air.location_index", i32 0, i32 1, !"air.sample", !"air.arg_type_name", !"texture2d<float, sample>", !"air.arg_name", !"g_tex_view"}
!17 = !{i32 4, !"air.sampler", !"air.location_index", i32 0, i32 1, !"air.arg_type_name", !"sampler", !"air.arg_name", !"g_tex_sampler"}
!18 = !{!19, !21}
!19 = distinct !{!19, !20, !"air-alias-scope-textures"}
!20 = distinct !{!20, !"air-alias-scopes(fragmentMain)"}
!21 = distinct !{!21, !20, !"air-alias-scope-samplers"}
