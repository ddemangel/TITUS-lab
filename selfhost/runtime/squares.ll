; Linux x86-64, called after the AVX2 check. The caller passes a non-empty
; multiple of four. Keep arithmetic modular until the range test succeeds.
target triple = "x86_64-pc-linux-gnu"
declare i64 @llvm.vector.reduce.add.v4i64(<4 x i64>)
declare i64 @llvm.vector.reduce.or.v4i64(<4 x i64>)

define i64 @tt_squares_avx2(ptr nocapture readonly %items, i64 %count, i64 %bound) nounwind {
entry:
  %limit = shl i64 %bound, 1
  %one = insertelement <4 x i64> poison, i64 %bound, i32 0
  %bias = shufflevector <4 x i64> %one, <4 x i64> poison, <4 x i32> zeroinitializer
  br label %loop
loop:
  %i = phi i64 [0, %entry], [%next, %loop]
  %s = phi <4 x i64> [zeroinitializer, %entry], [%acc, %loop]
  %mask = phi <4 x i64> [zeroinitializer, %entry], [%range, %loop]
  %p = getelementptr i64, ptr %items, i64 %i
  %x = load <4 x i64>, ptr %p, align 8
  ; Addition modulo 2^64 maps [-bound, bound) to [0, 2*bound).
  %biased = add <4 x i64> %x, %bias
  %range = or <4 x i64> %mask, %biased
  %low = trunc <4 x i64> %x to <4 x i32>
  %wide = sext <4 x i32> %low to <4 x i64>
  %squared = mul <4 x i64> %wide, %wide
  %acc = add <4 x i64> %s, %squared
  %next = add i64 %i, 4
  %more = icmp ult i64 %next, %count
  br i1 %more, label %loop, label %exit
exit:
  %flags = call i64 @llvm.vector.reduce.or.v4i64(<4 x i64> %range)
  %valid = icmp ult i64 %flags, %limit
  %sum = call i64 @llvm.vector.reduce.add.v4i64(<4 x i64> %acc)
  %result = select i1 %valid, i64 %sum, i64 -1
  ret i64 %result
}

; Signed inner product. All speculative arithmetic wraps until both masks
; have been checked. The caller bounds count so every valid prefix fits i64.
define i64 @tt_dot_avx2(ptr nocapture readonly %a, ptr nocapture readonly %b, i64 %count, i64 %bound) nounwind {
entry:
  %limit = shl i64 %bound, 1
  %one = insertelement <4 x i64> poison, i64 %bound, i32 0
  %bias = shufflevector <4 x i64> %one, <4 x i64> poison, <4 x i32> zeroinitializer
  br label %loop
loop:
  %i = phi i64 [0, %entry], [%next, %loop]
  %s = phi <4 x i64> [zeroinitializer, %entry], [%acc, %loop]
  %mask = phi <4 x i64> [zeroinitializer, %entry], [%range, %loop]
  %pa = getelementptr i64, ptr %a, i64 %i
  %pb = getelementptr i64, ptr %b, i64 %i
  %x = load <4 x i64>, ptr %pa, align 8
  %y = load <4 x i64>, ptr %pb, align 8
  %bx = add <4 x i64> %x, %bias
  %by = add <4 x i64> %y, %bias
  %both = or <4 x i64> %bx, %by
  %range = or <4 x i64> %mask, %both
  %xl = trunc <4 x i64> %x to <4 x i32>
  %yl = trunc <4 x i64> %y to <4 x i32>
  %xx = sext <4 x i32> %xl to <4 x i64>
  %yy = sext <4 x i32> %yl to <4 x i64>
  %prod = mul <4 x i64> %xx, %yy
  %acc = add <4 x i64> %s, %prod
  %next = add i64 %i, 4
  %more = icmp ult i64 %next, %count
  br i1 %more, label %loop, label %exit
exit:
  %flags = call i64 @llvm.vector.reduce.or.v4i64(<4 x i64> %range)
  %valid = icmp ult i64 %flags, %limit
  %sum = call i64 @llvm.vector.reduce.add.v4i64(<4 x i64> %acc)
  %result = select i1 %valid, i64 %sum, i64 -9223372036854775808
  ret i64 %result
}

; Sum a non-empty multiple of four. With count * bound < 2^63, every
; accepted prefix fits and INT64_MIN can only be a retry signal.
define i64 @tt_sum_avx2(ptr nocapture readonly %items, i64 %count, i64 %bound) nounwind {
entry:
  %limit = shl i64 %bound, 1
  %one = insertelement <4 x i64> poison, i64 %bound, i32 0
  %bias = shufflevector <4 x i64> %one, <4 x i64> poison, <4 x i32> zeroinitializer
  br label %loop
loop:
  %i = phi i64 [0, %entry], [%next, %loop]
  %s = phi <4 x i64> [zeroinitializer, %entry], [%acc, %loop]
  %mask = phi <4 x i64> [zeroinitializer, %entry], [%range, %loop]
  %p = getelementptr i64, ptr %items, i64 %i
  %x = load <4 x i64>, ptr %p, align 8
  ; Addition modulo 2^64 maps [-bound, bound) to [0, 2*bound).
  %biased = add <4 x i64> %x, %bias
  %range = or <4 x i64> %mask, %biased
  %acc = add <4 x i64> %s, %x
  %next = add i64 %i, 4
  %more = icmp ult i64 %next, %count
  br i1 %more, label %loop, label %exit
exit:
  %flags = call i64 @llvm.vector.reduce.or.v4i64(<4 x i64> %range)
  %valid = icmp ult i64 %flags, %limit
  %sum = call i64 @llvm.vector.reduce.add.v4i64(<4 x i64> %acc)
  %result = select i1 %valid, i64 %sum, i64 -9223372036854775808
  ret i64 %result
}

declare i64 @llvm.vector.reduce.smin.v4i64(<4 x i64>)

; Signed integer list prefix, count is positive and divisible by four.
define i64 @tt_min_avx2(ptr nocapture readonly %items, i64 %count) nounwind {
entry:
  %first = load <4 x i64>, ptr %items, align 8
  br label %loop
loop:
  %i = phi i64 [0, %entry], [%next, %loop]
  %s = phi <4 x i64> [%first, %entry], [%acc, %loop]
  %p = getelementptr i64, ptr %items, i64 %i
  %x = load <4 x i64>, ptr %p, align 8
  %better = icmp slt <4 x i64> %x, %s
  %acc = select <4 x i1> %better, <4 x i64> %x, <4 x i64> %s
  %next = add i64 %i, 4
  %more = icmp ult i64 %next, %count
  br i1 %more, label %loop, label %exit
exit:
  %result = call i64 @llvm.vector.reduce.smin.v4i64(<4 x i64> %acc)
  ret i64 %result
}

declare i64 @llvm.vector.reduce.smax.v4i64(<4 x i64>)

; Signed integer list prefix, count is positive and divisible by four.
define i64 @tt_max_avx2(ptr nocapture readonly %items, i64 %count) nounwind {
entry:
  %first = load <4 x i64>, ptr %items, align 8
  br label %loop
loop:
  %i = phi i64 [0, %entry], [%next, %loop]
  %s = phi <4 x i64> [%first, %entry], [%acc, %loop]
  %p = getelementptr i64, ptr %items, i64 %i
  %x = load <4 x i64>, ptr %p, align 8
  %better = icmp sgt <4 x i64> %x, %s
  %acc = select <4 x i1> %better, <4 x i64> %x, <4 x i64> %s
  %next = add i64 %i, 4
  %more = icmp ult i64 %next, %count
  br i1 %more, label %loop, label %exit
exit:
  %result = call i64 @llvm.vector.reduce.smax.v4i64(<4 x i64> %acc)
  ret i64 %result
}

; Signed integer list prefix, count is positive and divisible by four.
define i64 @tt_count_equal_avx2(ptr nocapture readonly %items, i64 %count, i64 %wanted) nounwind {
entry:
  %one = insertelement <4 x i64> poison, i64 %wanted, i32 0
  %target = shufflevector <4 x i64> %one, <4 x i64> poison, <4 x i32> zeroinitializer
  br label %loop
loop:
  %i = phi i64 [0, %entry], [%next, %loop]
  %s = phi <4 x i64> [zeroinitializer, %entry], [%acc, %loop]
  %p = getelementptr i64, ptr %items, i64 %i
  %x = load <4 x i64>, ptr %p, align 8
  %mask = icmp eq <4 x i64> %x, %target
  %bits = zext <4 x i1> %mask to <4 x i64>
  %acc = add <4 x i64> %s, %bits
  %next = add i64 %i, 4
  %more = icmp ult i64 %next, %count
  br i1 %more, label %loop, label %exit
exit:
  %result = call i64 @llvm.vector.reduce.add.v4i64(<4 x i64> %acc)
  ret i64 %result
}
