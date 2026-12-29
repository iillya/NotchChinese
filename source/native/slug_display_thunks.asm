; ABI-preserving observation thunks. Stack arguments and return registers are
; left to the original method; only the UTF-8 text argument may be returned by
; the observer. Probe observers always return the exact original pointer.
option casemap:none
EXTERN NotchSlugObserve:PROC
EXTERN NotchSlugDrawOriginal:QWORD
EXTERN NotchSlugWidthOriginal:QWORD
EXTERN NotchSlugHeightOriginal:QWORD
.code
SLUG_THUNK MACRO methodName, methodKind, originalName, textSlot
PUBLIC methodName
methodName PROC FRAME
    sub rsp, 0e8h
    .allocstack 0e8h
    .endprolog
    mov [rsp+28h], rax
    mov [rsp+30h], rcx
    mov [rsp+38h], rdx
    mov [rsp+40h], r8
    mov [rsp+48h], r9
    mov [rsp+50h], r10
    mov [rsp+58h], r11
    movaps [rsp+70h], xmm0
    movaps [rsp+80h], xmm1
    movaps [rsp+90h], xmm2
    movaps [rsp+0a0h], xmm3
    movaps [rsp+0b0h], xmm4
    movaps [rsp+0c0h], xmm5
    lea rax, [rsp+0e8h]
    mov [rsp+20h], rax
    mov r8, [rax]
    mov r9, [rsp+30h]
    mov rdx, [rsp+textSlot]
    mov ecx, methodKind
    call NotchSlugObserve
    mov [rsp+textSlot], rax
    movaps xmm0, [rsp+70h]
    movaps xmm1, [rsp+80h]
    movaps xmm2, [rsp+90h]
    movaps xmm3, [rsp+0a0h]
    movaps xmm4, [rsp+0b0h]
    movaps xmm5, [rsp+0c0h]
    mov rax, [rsp+28h]
    mov rcx, [rsp+30h]
    mov rdx, [rsp+38h]
    mov r8, [rsp+40h]
    mov r9, [rsp+48h]
    mov r10, [rsp+50h]
    mov r11, [rsp+58h]
    add rsp, 0e8h
    jmp QWORD PTR [originalName]
methodName ENDP
ENDM
SLUG_THUNK NotchSlugDrawHook, 0, NotchSlugDrawOriginal, 38h
SLUG_THUNK NotchSlugWidthHook, 1, NotchSlugWidthOriginal, 38h
SLUG_THUNK NotchSlugHeightHook, 2, NotchSlugHeightOriginal, 38h
END
