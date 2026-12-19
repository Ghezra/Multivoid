; The call-home drill's probe (hook_unwind.h): the bytes MinHook steals from it end in a call.
EXTERN hook_unwind_probe_callee:QWORD
_TEXT SEGMENT
hook_unwind_probe PROC FRAME
    sub rsp, 28h
    .allocstack 28h
    .endprolog
    call qword ptr [hook_unwind_probe_callee]
    add rsp, 28h
    ret
hook_unwind_probe ENDP
_TEXT ENDS
END
