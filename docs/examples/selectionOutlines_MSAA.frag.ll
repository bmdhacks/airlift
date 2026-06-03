; ModuleID = 'out_fragmentMain.air'
source_filename = "fragmentMain"
target datalayout = "e-p:64:64:64-i1:8:8-i8:8:8-i16:16:16-i32:32:32-i64:64:64-f32:32:32-f64:64:64-v16:16:16-v24:32:32-v32:32:32-v48:64:64-v64:64:64-v96:128:128-v128:128:128-v192:256:256-v256:256:256-v512:512:512-v1024:1024:1024-n8:16:32"
target triple = "air64-apple-macosx10.13.0"

; Function Attrs: nounwind memory(read)
define <{ <4 x float> }> @fragmentMain(<4 x float> %0, <2 x float> %1, ptr addrspace(1) %2, ptr addrspace(2) nocapture readnone %3, ptr addrspace(1) nocapture readonly %4, ptr addrspace(2) nocapture readnone %5) local_unnamed_addr #0 {
  %7 = tail call i32 @air.get_width_texture_2d_ms(ptr addrspace(1) nocapture readonly %2) #1, !alias.scope !19
  %8 = tail call i32 @air.get_height_texture_2d_ms(ptr addrspace(1) nocapture readonly %2) #1, !alias.scope !19
  %9 = insertelement <2 x i32> undef, i32 %7, i64 0
  %10 = insertelement <2 x i32> %9, i32 %8, i64 1
  %11 = tail call fast <2 x float> @air.convert.f.v2f32.s.v2i32(<2 x i32> %10) #2
  %12 = fmul fast <2 x float> %11, %1
  %13 = tail call <2 x i32> @air.convert.s.v2i32.f.v2f32(<2 x float> %12) #2
  %14 = tail call i32 @air.get_num_samples_texture_2d_ms(ptr addrspace(1) nocapture readonly %2) #1, !alias.scope !19
  %15 = icmp sgt i32 %14, 0
  br i1 %15, label %16, label %33

16:                                               ; preds = %6
  %17 = tail call fast float @air.convert.f.f32.s.i32(i32 %14) #2
  %18 = fdiv fast float 2.500000e-01, %17
  %19 = fmul fast float %18, 2.000000e+00
  %20 = fmul fast float %18, 7.500000e-01
  %21 = add <2 x i32> %13, splat (i32 -1)
  %22 = insertelement <4 x float> undef, float %19, i64 0
  %23 = shufflevector <4 x float> %22, <4 x float> undef, <4 x i32> zeroinitializer
  %24 = add <2 x i32> %13, <i32 1, i32 -1>
  %25 = add <2 x i32> %13, <i32 -1, i32 1>
  %26 = add <2 x i32> %13, splat (i32 1)
  %27 = add <2 x i32> %13, splat (i32 -2)
  %28 = insertelement <4 x float> undef, float %20, i64 0
  %29 = shufflevector <4 x float> %28, <4 x float> undef, <4 x i32> zeroinitializer
  %30 = add <2 x i32> %13, <i32 2, i32 -2>
  %31 = add <2 x i32> %13, <i32 -2, i32 2>
  %32 = add <2 x i32> %13, splat (i32 2)
  br label %37

33:                                               ; preds = %122, %6
  %34 = phi <4 x float> [ zeroinitializer, %6 ], [ %133, %122 ]
  %35 = shufflevector <4 x float> <float 1.000000e+00, float 0x3FE91EB860000000, float undef, float undef>, <4 x float> %34, <4 x i32> <i32 0, i32 1, i32 5, i32 4>
  %36 = insertvalue <{ <4 x float> }> undef, <4 x float> %35, 0
  ret <{ <4 x float> }> %36

37:                                               ; preds = %122, %16
  %38 = phi <4 x float> [ zeroinitializer, %16 ], [ %133, %122 ]
  %39 = phi i32 [ 0, %16 ], [ %134, %122 ]
  %40 = tail call fast <4 x float> @air.read_texture_2d_ms.v4f32(ptr addrspace(1) nocapture readonly %2, <2 x i32> %13, i32 %39, i32 1) #1, !alias.scope !19
  %41 = tail call fast <4 x float> @air.read_texture_2d_ms.v4f32(ptr addrspace(1) nocapture readonly %4, <2 x i32> %13, i32 %39, i32 1) #1, !alias.scope !19
  %42 = extractelement <4 x float> %41, i64 0
  %43 = tail call fast <4 x float> @air.read_texture_2d_ms.v4f32(ptr addrspace(1) nocapture readonly %2, <2 x i32> %21, i32 %39, i32 1) #1, !alias.scope !19
  %44 = extractelement <4 x float> %43, i64 1
  %45 = extractelement <4 x float> %40, i64 1
  %46 = fcmp fast oeq float %44, %45
  br i1 %46, label %52, label %47

47:                                               ; preds = %37
  %48 = tail call fast <4 x float> @air.read_texture_2d_ms.v4f32(ptr addrspace(1) nocapture readonly %4, <2 x i32> %21, i32 %39, i32 1) #1, !alias.scope !19
  %49 = extractelement <4 x float> %48, i64 0
  %50 = fcmp fast olt float %49, %42
  %51 = select i1 %50, <4 x float> zeroinitializer, <4 x float> <float 1.000000e+00, float 0.000000e+00, float 0.000000e+00, float 0.000000e+00>
  br label %52

52:                                               ; preds = %47, %37
  %53 = phi <4 x float> [ zeroinitializer, %37 ], [ %51, %47 ]
  %54 = tail call fast <4 x float> @air.read_texture_2d_ms.v4f32(ptr addrspace(1) nocapture readonly %2, <2 x i32> %24, i32 %39, i32 1) #1, !alias.scope !19
  %55 = extractelement <4 x float> %54, i64 1
  %56 = fcmp fast oeq float %55, %45
  br i1 %56, label %62, label %57

57:                                               ; preds = %52
  %58 = tail call fast <4 x float> @air.read_texture_2d_ms.v4f32(ptr addrspace(1) nocapture readonly %4, <2 x i32> %24, i32 %39, i32 1) #1, !alias.scope !19
  %59 = extractelement <4 x float> %58, i64 0
  %60 = fcmp fast olt float %59, %42
  %61 = select i1 %60, <4 x float> zeroinitializer, <4 x float> <float 1.000000e+00, float 0.000000e+00, float 0.000000e+00, float 0.000000e+00>
  br label %62

62:                                               ; preds = %57, %52
  %63 = phi <4 x float> [ zeroinitializer, %52 ], [ %61, %57 ]
  %64 = tail call fast <4 x float> @air.read_texture_2d_ms.v4f32(ptr addrspace(1) nocapture readonly %2, <2 x i32> %25, i32 %39, i32 1) #1, !alias.scope !19
  %65 = extractelement <4 x float> %64, i64 1
  %66 = fcmp fast oeq float %65, %45
  br i1 %66, label %72, label %67

67:                                               ; preds = %62
  %68 = tail call fast <4 x float> @air.read_texture_2d_ms.v4f32(ptr addrspace(1) nocapture readonly %4, <2 x i32> %25, i32 %39, i32 1) #1, !alias.scope !19
  %69 = extractelement <4 x float> %68, i64 0
  %70 = fcmp fast olt float %69, %42
  %71 = select i1 %70, <4 x float> zeroinitializer, <4 x float> <float 1.000000e+00, float 0.000000e+00, float 0.000000e+00, float 0.000000e+00>
  br label %72

72:                                               ; preds = %67, %62
  %73 = phi <4 x float> [ zeroinitializer, %62 ], [ %71, %67 ]
  %74 = tail call fast <4 x float> @air.read_texture_2d_ms.v4f32(ptr addrspace(1) nocapture readonly %2, <2 x i32> %26, i32 %39, i32 1) #1, !alias.scope !19
  %75 = extractelement <4 x float> %74, i64 1
  %76 = fcmp fast oeq float %75, %45
  br i1 %76, label %82, label %77

77:                                               ; preds = %72
  %78 = tail call fast <4 x float> @air.read_texture_2d_ms.v4f32(ptr addrspace(1) nocapture readonly %4, <2 x i32> %26, i32 %39, i32 1) #1, !alias.scope !19
  %79 = extractelement <4 x float> %78, i64 0
  %80 = fcmp fast olt float %79, %42
  %81 = select i1 %80, <4 x float> zeroinitializer, <4 x float> <float 1.000000e+00, float 0.000000e+00, float 0.000000e+00, float 0.000000e+00>
  br label %82

82:                                               ; preds = %77, %72
  %83 = phi <4 x float> [ zeroinitializer, %72 ], [ %81, %77 ]
  %84 = tail call fast <4 x float> @air.read_texture_2d_ms.v4f32(ptr addrspace(1) nocapture readonly %2, <2 x i32> %27, i32 %39, i32 1) #1, !alias.scope !19
  %85 = extractelement <4 x float> %84, i64 1
  %86 = fcmp fast oeq float %85, %45
  br i1 %86, label %92, label %87

87:                                               ; preds = %82
  %88 = tail call fast <4 x float> @air.read_texture_2d_ms.v4f32(ptr addrspace(1) nocapture readonly %4, <2 x i32> %27, i32 %39, i32 1) #1, !alias.scope !19
  %89 = extractelement <4 x float> %88, i64 0
  %90 = fcmp fast olt float %89, %42
  %91 = select i1 %90, <4 x float> zeroinitializer, <4 x float> <float 1.000000e+00, float 0.000000e+00, float 0.000000e+00, float 0.000000e+00>
  br label %92

92:                                               ; preds = %87, %82
  %93 = phi <4 x float> [ zeroinitializer, %82 ], [ %91, %87 ]
  %94 = tail call fast <4 x float> @air.read_texture_2d_ms.v4f32(ptr addrspace(1) nocapture readonly %2, <2 x i32> %30, i32 %39, i32 1) #1, !alias.scope !19
  %95 = extractelement <4 x float> %94, i64 1
  %96 = fcmp fast oeq float %95, %45
  br i1 %96, label %102, label %97

97:                                               ; preds = %92
  %98 = tail call fast <4 x float> @air.read_texture_2d_ms.v4f32(ptr addrspace(1) nocapture readonly %4, <2 x i32> %30, i32 %39, i32 1) #1, !alias.scope !19
  %99 = extractelement <4 x float> %98, i64 0
  %100 = fcmp fast olt float %99, %42
  %101 = select i1 %100, <4 x float> zeroinitializer, <4 x float> <float 1.000000e+00, float 0.000000e+00, float 0.000000e+00, float 0.000000e+00>
  br label %102

102:                                              ; preds = %97, %92
  %103 = phi <4 x float> [ zeroinitializer, %92 ], [ %101, %97 ]
  %104 = tail call fast <4 x float> @air.read_texture_2d_ms.v4f32(ptr addrspace(1) nocapture readonly %2, <2 x i32> %31, i32 %39, i32 1) #1, !alias.scope !19
  %105 = extractelement <4 x float> %104, i64 1
  %106 = fcmp fast oeq float %105, %45
  br i1 %106, label %112, label %107

107:                                              ; preds = %102
  %108 = tail call fast <4 x float> @air.read_texture_2d_ms.v4f32(ptr addrspace(1) nocapture readonly %4, <2 x i32> %31, i32 %39, i32 1) #1, !alias.scope !19
  %109 = extractelement <4 x float> %108, i64 0
  %110 = fcmp fast olt float %109, %42
  %111 = select i1 %110, <4 x float> zeroinitializer, <4 x float> <float 1.000000e+00, float 0.000000e+00, float 0.000000e+00, float 0.000000e+00>
  br label %112

112:                                              ; preds = %107, %102
  %113 = phi <4 x float> [ zeroinitializer, %102 ], [ %111, %107 ]
  %114 = tail call fast <4 x float> @air.read_texture_2d_ms.v4f32(ptr addrspace(1) nocapture readonly %2, <2 x i32> %32, i32 %39, i32 1) #1, !alias.scope !19
  %115 = extractelement <4 x float> %114, i64 1
  %116 = fcmp fast oeq float %115, %45
  br i1 %116, label %122, label %117

117:                                              ; preds = %112
  %118 = tail call fast <4 x float> @air.read_texture_2d_ms.v4f32(ptr addrspace(1) nocapture readonly %4, <2 x i32> %32, i32 %39, i32 1) #1, !alias.scope !19
  %119 = extractelement <4 x float> %118, i64 0
  %120 = fcmp fast olt float %119, %42
  %121 = select i1 %120, <4 x float> zeroinitializer, <4 x float> <float 1.000000e+00, float 0.000000e+00, float 0.000000e+00, float 0.000000e+00>
  br label %122

122:                                              ; preds = %117, %112
  %123 = phi <4 x float> [ zeroinitializer, %112 ], [ %121, %117 ]
  %124 = fadd fast <4 x float> %103, %93
  %125 = fadd fast <4 x float> %124, %113
  %126 = fadd fast <4 x float> %125, %123
  %127 = fmul fast <4 x float> %126, %29
  %128 = fadd fast <4 x float> %63, %53
  %129 = fadd fast <4 x float> %128, %73
  %130 = fadd fast <4 x float> %129, %83
  %131 = fmul fast <4 x float> %130, %23
  %132 = fadd fast <4 x float> %127, %38
  %133 = fadd fast <4 x float> %132, %131
  %134 = add nuw nsw i32 %39, 1
  %135 = icmp eq i32 %134, %14
  br i1 %135, label %33, label %37, !llvm.loop !22
}

; Function Attrs: nounwind memory(argmem: read)
declare <4 x float> @air.read_texture_2d_ms.v4f32(ptr addrspace(1) nocapture readonly, <2 x i32>, i32, i32) local_unnamed_addr #1

; Function Attrs: nounwind memory(none)
declare float @air.convert.f.f32.s.i32(i32) local_unnamed_addr #2

; Function Attrs: nounwind memory(argmem: read)
declare i32 @air.get_num_samples_texture_2d_ms(ptr addrspace(1) nocapture readonly) local_unnamed_addr #1

; Function Attrs: nounwind memory(none)
declare <2 x i32> @air.convert.s.v2i32.f.v2f32(<2 x float>) local_unnamed_addr #2

; Function Attrs: nounwind memory(none)
declare <2 x float> @air.convert.f.v2f32.s.v2i32(<2 x i32>) local_unnamed_addr #2

; Function Attrs: nounwind memory(argmem: read)
declare i32 @air.get_height_texture_2d_ms(ptr addrspace(1) nocapture readonly) local_unnamed_addr #1

; Function Attrs: nounwind memory(argmem: read)
declare i32 @air.get_width_texture_2d_ms(ptr addrspace(1) nocapture readonly) local_unnamed_addr #1

attributes #0 = { nounwind memory(read) "approx-func-fp-math"="true" "frame-pointer"="all" "min-legal-vector-width"="128" "no-builtins" "no-infs-fp-math"="true" "no-nans-fp-math"="true" "no-signed-zeros-fp-math"="true" "no-trapping-math"="true" "stack-protector-buffer-size"="8" "unsafe-fp-math"="true" }
attributes #1 = { nounwind memory(argmem: read) }
attributes #2 = { nounwind memory(none) }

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
!12 = !{!13, !14, !15, !16, !17, !18}
!13 = !{i32 0, !"air.position", !"air.center", !"air.no_perspective", !"air.arg_type_name", !"float4", !"air.arg_name", !"pos"}
!14 = !{i32 1, !"air.fragment_input", !"user(TEXCOORD0)", !"air.center", !"air.perspective", !"air.arg_type_name", !"float2", !"air.arg_name", !"uv"}
!15 = !{i32 2, !"air.texture", !"air.location_index", i32 0, i32 1, !"air.read", !"air.arg_type_name", !"texture2d_ms<float, read>", !"air.arg_name", !"g_objectIdBuffer_view"}
!16 = !{i32 3, !"air.sampler", !"air.location_index", i32 0, i32 1, !"air.arg_type_name", !"sampler", !"air.arg_name", !"g_objectIdBuffer_sampler"}
!17 = !{i32 4, !"air.texture", !"air.location_index", i32 1, i32 1, !"air.read", !"air.arg_type_name", !"texture2d_ms<float, read>", !"air.arg_name", !"g_depthBuffer_view"}
!18 = !{i32 5, !"air.sampler", !"air.location_index", i32 1, i32 1, !"air.arg_type_name", !"sampler", !"air.arg_name", !"g_depthBuffer_sampler"}
!19 = !{!20}
!20 = distinct !{!20, !21, !"air-alias-scope-textures"}
!21 = distinct !{!21, !"air-alias-scopes(fragmentMain)"}
!22 = distinct !{!22, !23}
!23 = !{!"llvm.loop.mustprogress"}
