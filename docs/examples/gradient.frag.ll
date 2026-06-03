; ModuleID = '/tmp/air_ll/bc/gradient.frag/fragmentMain.air'
source_filename = "fragmentMain"
target datalayout = "e-p:64:64:64-i1:8:8-i8:8:8-i16:16:16-i32:32:32-i64:64:64-f32:32:32-f64:64:64-v16:16:16-v24:32:32-v32:32:32-v48:64:64-v64:64:64-v96:128:128-v128:128:128-v192:256:256-v256:256:256-v512:512:512-v1024:1024:1024-n8:16:32"
target triple = "air64-apple-macosx10.13.0"

%struct.Cbuffer_1 = type { <4 x float>, <4 x float> }

; Function Attrs: nounwind memory(none)
define <{ <4 x float> }> @fragmentMain(<4 x float> %0, <2 x float> %1, ptr addrspace(2) nocapture readonly dereferenceable(32) %2) local_unnamed_addr #0 {
  %4 = getelementptr inbounds %struct.Cbuffer_1, ptr addrspace(2) %2, i64 0, i32 0
  %5 = load <4 x float>, ptr addrspace(2) %4, align 16, !tbaa !17
  %6 = getelementptr inbounds %struct.Cbuffer_1, ptr addrspace(2) %2, i64 0, i32 1
  %7 = load <4 x float>, ptr addrspace(2) %6, align 16, !tbaa !17
  %8 = shufflevector <2 x float> %1, <2 x float> undef, <4 x i32> <i32 1, i32 1, i32 1, i32 1>
  %9 = tail call fast <4 x float> @air.mix.v4f32(<4 x float> %5, <4 x float> %7, <4 x float> %8) #1
  %10 = insertvalue <{ <4 x float> }> undef, <4 x float> %9, 0
  ret <{ <4 x float> }> %10
}

; Function Attrs: nounwind memory(none)
declare <4 x float> @air.mix.v4f32(<4 x float>, <4 x float>, <4 x float>) local_unnamed_addr #1

attributes #0 = { nounwind memory(none) "approx-func-fp-math"="true" "frame-pointer"="all" "min-legal-vector-width"="128" "no-builtins" "no-infs-fp-math"="true" "no-nans-fp-math"="true" "no-signed-zeros-fp-math"="true" "no-trapping-math"="true" "stack-protector-buffer-size"="8" "unsafe-fp-math"="true" }
attributes #1 = { nounwind memory(none) }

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
!12 = !{!13, !14, !15}
!13 = !{i32 0, !"air.position", !"air.center", !"air.no_perspective", !"air.arg_type_name", !"float4", !"air.arg_name", !"pos"}
!14 = !{i32 1, !"air.fragment_input", !"user(TEXCOORD0)", !"air.center", !"air.perspective", !"air.arg_type_name", !"float2", !"air.arg_name", !"uv"}
!15 = !{i32 2, !"air.buffer", !"air.buffer_size", i32 32, !"air.location_index", i32 1, i32 1, !"air.read", !"air.struct_type_info", !16, !"air.arg_type_size", i32 32, !"air.arg_type_align_size", i32 16, !"air.arg_type_name", !"Cbuffer_1", !"air.arg_name", !"g_cbuffer_1"}
!16 = !{i32 0, i32 16, i32 0, !"float4", !"g_top", i32 16, i32 16, i32 0, !"float4", !"g_bottom"}
!17 = !{!18, !18, i64 0}
!18 = !{!"omnipotent char", !19, i64 0}
!19 = !{!"Simple C++ TBAA"}
