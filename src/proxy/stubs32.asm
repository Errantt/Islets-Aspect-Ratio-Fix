; 32-bit twin of stubs.asm. Each exported stub jumps straight to the real System32
; function; the stdcall arguments on the stack pass through untouched.
.686
.model flat, C
EXTERN g_realFns:DWORD

STUB MACRO name, idx
PUBLIC proxy_&name
proxy_&name PROC
    jmp DWORD PTR [g_realFns + idx * 4]
proxy_&name ENDP
ENDM

.code
INCLUDE exports.inc
END
