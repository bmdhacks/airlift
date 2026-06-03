; ModuleID = 'out_fragmentMain.air'
source_filename = "fragmentMain"
target datalayout = "e-p:64:64:64-i1:8:8-i8:8:8-i16:16:16-i32:32:32-i64:64:64-f32:32:32-f64:64:64-v16:16:16-v24:32:32-v32:32:32-v48:64:64-v64:64:64-v96:128:128-v128:128:128-v192:256:256-v256:256:256-v512:512:512-v1024:1024:1024-n8:16:32"
target triple = "air64-apple-macosx10.13.0"

%struct.Cbuffer_1 = type { %"struct.metal::matrix", <4 x float>, <4 x float>, <4 x float>, <4 x float> }
%"struct.metal::matrix" = type { [4 x <4 x float>] }

; Function Attrs: convergent nounwind
define <{ <4 x float> }> @fragmentMain(<4 x float> %0, <2 x float> %1, <4 x float> %2, ptr addrspace(2) nocapture readonly dereferenceable(128) %3, ptr addrspace(1) nocapture readonly %4, ptr addrspace(2) nocapture readonly %5, ptr addrspace(1) %6, ptr addrspace(2) nocapture readonly %7) local_unnamed_addr #0 {
  %9 = tail call fast <4 x float> @air.sample_texture_2d.v4f32(ptr addrspace(1) nocapture readonly %4, ptr addrspace(2) nocapture readonly %5, <2 x float> %1, i1 true, <2 x i32> zeroinitializer, i1 false, float 0.000000e+00, i32 0) #2, !alias.scope !22
  %10 = extractelement <4 x float> %9, i64 0
  %11 = fcmp fast ugt float %10, 0.000000e+00
  br i1 %11, label %13, label %12

12:                                               ; preds = %8
  tail call void @air.discard_fragment() #1
  br label %22

13:                                               ; preds = %8
  %14 = fmul fast float %10, 2.550000e+02
  %15 = fadd fast float %14, 0x3F847AE140000000
  %16 = getelementptr inbounds %struct.Cbuffer_1, ptr addrspace(2) %3, i64 0, i32 3
  %17 = load <4 x float>, ptr addrspace(2) %16, align 16
  %18 = extractelement <4 x float> %17, i64 0
  %19 = fmul fast float %18, %15
  %20 = insertelement <2 x float> <float undef, float 5.000000e-01>, float %19, i64 0
  %21 = tail call fast <4 x float> @air.sample_texture_2d.v4f32(ptr addrspace(1) nocapture readonly %6, ptr addrspace(2) nocapture readonly %7, <2 x float> %20, i1 true, <2 x i32> zeroinitializer, i1 false, float 0.000000e+00, i32 0) #2, !alias.scope !22
  br label %22

22:                                               ; preds = %13, %12
  %23 = phi <4 x float> [ %9, %12 ], [ %21, %13 ]
  %24 = extractelement <4 x float> %23, i64 3
  %25 = fcmp fast ugt float %24, 0.000000e+00
  br i1 %25, label %27, label %26

26:                                               ; preds = %22
  tail call void @air.discard_fragment() #1
  br label %27

27:                                               ; preds = %26, %22
  %28 = shufflevector <4 x float> %23, <4 x float> undef, <3 x i32> <i32 3, i32 3, i32 3>
  %29 = shufflevector <4 x float> %23, <4 x float> undef, <3 x i32> <i32 0, i32 1, i32 2>
  %30 = fmul fast <3 x float> %29, %28
  %31 = shufflevector <3 x float> %30, <3 x float> undef, <4 x i32> <i32 0, i32 1, i32 2, i32 poison>
  %32 = shufflevector <4 x float> %31, <4 x float> %23, <4 x i32> <i32 0, i32 1, i32 2, i32 7>
  %33 = fmul fast <4 x float> %32, %2
  %34 = insertvalue <{ <4 x float> }> undef, <4 x float> %33, 0
  ret <{ <4 x float> }> %34
}

; Function Attrs: nounwind
declare void @air.discard_fragment() local_unnamed_addr #1

; Function Attrs: convergent nounwind memory(argmem: read)
declare <4 x float> @air.sample_texture_2d.v4f32(ptr addrspace(1) nocapture readonly, ptr addrspace(2) nocapture readonly, <2 x float>, i1, <2 x i32>, i1, float, i32) local_unnamed_addr #2

attributes #0 = { convergent nounwind "approx-func-fp-math"="true" "frame-pointer"="all" "min-legal-vector-width"="128" "no-builtins" "no-infs-fp-math"="true" "no-nans-fp-math"="true" "no-signed-zeros-fp-math"="true" "no-trapping-math"="true" "stack-protector-buffer-size"="8" "unsafe-fp-math"="true" }
attributes #1 = { nounwind }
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
!12 = !{!13, !14, !15, !16, !18, !19, !20, !21}
!13 = !{i32 0, !"air.position", !"air.center", !"air.no_perspective", !"air.arg_type_name", !"float4", !"air.arg_name", !"pos"}
!14 = !{i32 1, !"air.fragment_input", !"user(TEXCOORD0)", !"air.center", !"air.perspective", !"air.arg_type_name", !"float2", !"air.arg_name", !"uv"}
!15 = !{i32 2, !"air.fragment_input", !"user(TEXCOORD1)", !"air.center", !"air.perspective", !"air.arg_type_name", !"float4", !"air.arg_name", !"color"}
!16 = !{i32 3, !"air.buffer", !"air.buffer_size", i32 128, !"air.location_index", i32 1, i32 1, !"air.read", !"air.struct_type_info", !17, !"air.arg_type_size", i32 128, !"air.arg_type_align_size", i32 16, !"air.arg_type_name", !"Cbuffer_1", !"air.arg_name", !"g_cbuffer_1"}
!17 = !{i32 0, i32 64, i32 0, !"float4x4", !"g_world", i32 64, i32 16, i32 0, !"float4", !"g_postMulColor", i32 80, i32 16, i32 0, !"float4", !"g_postAddColor", i32 96, i32 16, i32 0, !"float4", !"g_paletteData", i32 112, i32 16, i32 0, !"float4", !"g_refractionData"}
!18 = !{i32 4, !"air.texture", !"air.location_index", i32 0, i32 1, !"air.sample", !"air.arg_type_name", !"texture2d<float, sample>", !"air.arg_name", !"g_tex_view"}
!19 = !{i32 5, !"air.sampler", !"air.location_index", i32 0, i32 1, !"air.arg_type_name", !"sampler", !"air.arg_name", !"g_tex_sampler"}
!20 = !{i32 6, !"air.texture", !"air.location_index", i32 1, i32 1, !"air.sample", !"air.arg_type_name", !"texture2d<float, sample>", !"air.arg_name", !"g_pal_view"}
!21 = !{i32 7, !"air.sampler", !"air.location_index", i32 1, i32 1, !"air.arg_type_name", !"sampler", !"air.arg_name", !"g_pal_sampler"}
!22 = !{!23, !25}
!23 = distinct !{!23, !24, !"air-alias-scope-textures"}
!24 = distinct !{!24, !"air-alias-scopes(fragmentMain)"}
!25 = distinct !{!25, !24, !"air-alias-scope-samplers"}
