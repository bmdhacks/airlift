; ModuleID = '/tmp/air_ll/bc/skybox.vert/vertexMain.air'
source_filename = "vertexMain"
target datalayout = "e-p:64:64:64-i1:8:8-i8:8:8-i16:16:16-i32:32:32-i64:64:64-f32:32:32-f64:64:64-v16:16:16-v24:32:32-v32:32:32-v48:64:64-v64:64:64-v96:128:128-v128:128:128-v192:256:256-v256:256:256-v512:512:512-v1024:1024:1024-n8:16:32"
target triple = "air64-apple-macosx10.13.0"

%struct.Cbuffer_1 = type { %"struct.metal::matrix" }
%"struct.metal::matrix" = type { [4 x <4 x float>] }

; Function Attrs: norecurse nounwind memory(none)
define <{ <4 x float>, <3 x float> }> @vertexMain(<3 x float> %0, ptr addrspace(2) nocapture readonly dereferenceable(64) %1) local_unnamed_addr #0 {
  %3 = shufflevector <3 x float> %0, <3 x float> undef, <4 x i32> <i32 0, i32 1, i32 2, i32 poison>
  %4 = insertelement <4 x float> %3, float 1.000000e+00, i64 3
  %5 = getelementptr inbounds %struct.Cbuffer_1, ptr addrspace(2) %1, i64 0, i32 0, i32 0, i64 0
  %6 = load <4 x float>, ptr addrspace(2) %5, align 16, !tbaa !17
  %7 = shufflevector <3 x float> %0, <3 x float> undef, <4 x i32> <i32 0, i32 0, i32 0, i32 poison>
  %8 = fmul fast <4 x float> %6, %7
  %9 = getelementptr inbounds %struct.Cbuffer_1, ptr addrspace(2) %1, i64 0, i32 0, i32 0, i64 1
  %10 = load <4 x float>, ptr addrspace(2) %9, align 16, !tbaa !17
  %11 = shufflevector <3 x float> %0, <3 x float> undef, <4 x i32> <i32 1, i32 1, i32 1, i32 poison>
  %12 = fmul fast <4 x float> %10, %11
  %13 = fadd fast <4 x float> %12, %8
  %14 = getelementptr inbounds %struct.Cbuffer_1, ptr addrspace(2) %1, i64 0, i32 0, i32 0, i64 2
  %15 = load <4 x float>, ptr addrspace(2) %14, align 16, !tbaa !17
  %16 = shufflevector <3 x float> %0, <3 x float> undef, <4 x i32> <i32 2, i32 2, i32 2, i32 poison>
  %17 = fmul fast <4 x float> %15, %16
  %18 = fadd fast <4 x float> %13, %17
  %19 = getelementptr inbounds %struct.Cbuffer_1, ptr addrspace(2) %1, i64 0, i32 0, i32 0, i64 3
  %20 = load <4 x float>, ptr addrspace(2) %19, align 16, !tbaa !17
  %21 = fadd fast <4 x float> %18, %20
  %22 = shufflevector <4 x float> %21, <4 x float> undef, <3 x i32> <i32 0, i32 1, i32 2>
  %23 = insertvalue <{ <4 x float>, <3 x float> }> undef, <4 x float> %4, 0
  %24 = insertvalue <{ <4 x float>, <3 x float> }> %23, <3 x float> %22, 1
  ret <{ <4 x float>, <3 x float> }> %24
}

attributes #0 = { norecurse nounwind memory(none) "approx-func-fp-math"="true" "frame-pointer"="all" "min-legal-vector-width"="128" "no-builtins" "no-infs-fp-math"="true" "no-nans-fp-math"="true" "no-signed-zeros-fp-math"="true" "no-trapping-math"="true" "stack-protector-buffer-size"="8" "unsafe-fp-math"="true" }

!llvm.module.flags = !{!0, !1, !2}
!llvm.ident = !{!3}
!air.version = !{!4}
!air.language_version = !{!5}
!air.compile_options = !{!6, !7, !8}
!air.vertex = !{!9}

!0 = !{i32 1, !"Dwarf Version", i32 4}
!1 = !{i32 2, !"Debug Info Version", i32 3}
!2 = !{i32 1, !"wchar_size", i32 4}
!3 = !{!"Apple metal version 32023.101 (metalfe-32023.101)"}
!4 = !{i32 2, i32 0, i32 0}
!5 = !{!"Metal", i32 2, i32 0, i32 0}
!6 = !{!"air.compile.denorms_disable"}
!7 = !{!"air.compile.fast_math_enable"}
!8 = !{!"air.compile.framebuffer_fetch_disable"}
!9 = !{ptr @vertexMain, !10, !13}
!10 = !{!11, !12}
!11 = !{!"air.position", !"air.arg_type_name", !"float4", !"air.arg_name", !"pos"}
!12 = !{!"air.vertex_output", !"user(TEXCOORD0)", !"air.arg_type_name", !"float3", !"air.arg_name", !"dir"}
!13 = !{!14, !15}
!14 = !{i32 0, !"air.vertex_input", !"air.location_index", i32 0, i32 1, !"generated(__air_placeholder__)", !"air.arg_type_name", !"float3", !"air.arg_name", !"pos"}
!15 = !{i32 1, !"air.buffer", !"air.buffer_size", i32 64, !"air.location_index", i32 1, i32 1, !"air.read", !"air.struct_type_info", !16, !"air.arg_type_size", i32 64, !"air.arg_type_align_size", i32 16, !"air.arg_type_name", !"Cbuffer_1", !"air.arg_name", !"g_cbuffer_1"}
!16 = !{i32 0, i32 64, i32 0, !"float4x4", !"g_invProjView"}
!17 = !{!18, !18, i64 0}
!18 = !{!"omnipotent char", !19, i64 0}
!19 = !{!"Simple C++ TBAA"}
