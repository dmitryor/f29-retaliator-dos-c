.286

; Lets a C function decide what DOS does about a problem with a disk, in place
; of "Abort, Retry, Fail?" (mw_harderr in src/i_dos.h). Assembled twice, with
; near calls for the game (RETAL_SMALL_CODE) and with far ones for the tests.

_DATA SEGMENT WORD PUBLIC USE16 'DATA'
HardErrorCallback DD 0                  ; the C function
HardErrorStack    DW 0                  ; SP at the call to it
_DATA ENDS
DGROUP GROUP _DATA

_TEXT SEGMENT BYTE PUBLIC USE16 'CODE'
ASSUME CS:_TEXT, DS:DGROUP

; void mw_harderr(MwHardErrorHandler callback)
; Remembers the C function and installs HardErrorDispatch. Nothing removes it,
; because DOS puts its own handler back when the program ends.
; In:  DX:AX = the C function
; Trashes AX, DX.
PUBLIC mw_harderr_
IFDEF RETAL_SMALL_CODE
mw_harderr_ PROC NEAR
ELSE
mw_harderr_ PROC FAR
ENDIF
        push    ds
        push    bx
        mov     bx, DGROUP
        mov     ds, bx
        mov     WORD PTR HardErrorCallback, ax
        mov     WORD PTR HardErrorCallback + 2, dx
        push    cs
        pop     ds
        mov     dx, OFFSET HardErrorDispatch
        mov     ax, 2524h
        int     21h
        pop     bx
        pop     ds
        ret
mw_harderr_ ENDP

; The handler of INT 24h. Calls the C function and returns its answer.
; In, from DOS: AX = the drive and the kind of access, DI = the error code,
;               BP:SI = the header of the device
; To the C function: AX and DX = the first two, CX:BX = the header
; Out: AL = the answer (MW_HARDERR_FAIL). Trashes AH, keeps the rest.
; It runs on the stack of the program that called DOS.
HardErrorDispatch PROC FAR
        push    es
        push    ds
        push    bp
        push    di
        push    si
        push    dx
        push    cx
        push    bx
        push    ax
        mov     bx, DGROUP
        mov     ds, bx
        mov     HardErrorStack, sp
        mov     dx, di
        mov     cx, bp
        mov     bx, si
        call    DWORD PTR HardErrorCallback
        mov     sp, HardErrorStack
        pop     bx                      ; the old AX, dropped for the answer
        pop     bx
        pop     cx
        pop     dx
        pop     si
        pop     di
        pop     bp
        pop     ds
        pop     es
        iret
HardErrorDispatch ENDP

_TEXT ENDS
END
