; Each exported stub jumps straight to the real System32 function. Arguments
; and return value pass through untouched because nothing is touched here.
EXTERN g_realFns:QWORD

STUB MACRO name, idx
PUBLIC proxy_&name
proxy_&name PROC
    jmp QWORD PTR [g_realFns + idx * 8]
proxy_&name ENDP
ENDM

.code
INCLUDE exports.inc
END
