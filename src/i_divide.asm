.286

; What happens when a divide overflows, and the routines that install it.
;
; To put a point on the screen the renderer divides, and for a point too close
; to the eye the result does not fit in 16 bits. Nothing tests for that. The
; processor raises INT 00h, and the handler here gives up the mesh that is
; being drawn: it goes back to whoever asked for the mesh, as if that had
; returned normally. The game goes on with the next mesh.
; (doc/game/divide-unwind.md.)
;
; The entries in r_meshent.asm store the registers to go back to in the Saved
; words below, at the start of every mesh. So this works only while a mesh is
; drawn. A divide that overflows anywhere else jumps to a stack that is long
; gone. New code has to test before it divides. Three places do not, and
; neither does the original (doc/game/divide-unwind.md).
;
; Procedures are near in the game (RETAL_SMALL_CODE) and far in the tests and
; the profile images. The handler's RET has to match the call to the mesh.

_DATA SEGMENT WORD PUBLIC USE16 'DATA'
PUBLIC SavedSp
PUBLIC SavedBp
PUBLIC SavedSi
PUBLIC SavedDi
PUBLIC SavedDs
; The registers at the start of the mesh.
SavedSp         DW 0
SavedBp         DW 0
SavedSi         DW 0
SavedDi         DW 0
SavedDs         DW 0
PUBLIC UnwindCount
UnwindCount     DW 0                    ; meshes given up, for the tests
OldDivideOff    DW 0                    ; the handler that was there before
OldDivideSeg    DW 0
Installed       DB 0                    ; 1 while ours is in its place
_DATA ENDS
DGROUP GROUP _DATA

_TEXT SEGMENT BYTE PUBLIC USE16 'CODE'
ASSUME CS:_TEXT, DS:DGROUP, SS:DGROUP

; asm: DivideOverflowHandler f85a..f85f
; The handler. It does not return to the divide but to the caller of the mesh.
; It reads its words through SS, because DS can be anything at the divide.
; The original does not restore BP, SI, DI and DS. C code needs them.
;
; In:  SS = DGROUP, the Saved words from the start of this mesh
; Out: SP, BP, SI, DI and DS as at the start of the mesh; interrupts on
; Trashes AX, BX, CX, DX, ES (they hold whatever the renderer had in them)
IFDEF RETAL_SMALL_CODE
DivideOverflowHandler PROC NEAR
ELSE
DivideOverflowHandler PROC FAR
ENDIF
        inc     word ptr ss:UnwindCount
        mov     sp, word ptr ss:SavedSp
        mov     bp, word ptr ss:SavedBp
        mov     si, word ptr ss:SavedSi
        mov     di, word ptr ss:SavedDi
        mov     ds, word ptr ss:SavedDs
        sti
        ret
DivideOverflowHandler ENDP

; uint16_t DivideUnwindCount(void)
; Out: AX = how many meshes were given up. Keeps all other registers.
PUBLIC DivideUnwindCount_
IFDEF RETAL_SMALL_CODE
DivideUnwindCount_ PROC NEAR
ELSE
DivideUnwindCount_ PROC FAR
ENDIF
        mov     ax, word ptr ss:UnwindCount
        ret
DivideUnwindCount_ ENDP

; void DivideUnwindResetCount(void)
; Trashes AX.
PUBLIC DivideUnwindResetCount_
IFDEF RETAL_SMALL_CODE
DivideUnwindResetCount_ PROC NEAR
ELSE
DivideUnwindResetCount_ PROC FAR
ENDIF
        xor     ax, ax
        mov     word ptr ss:UnwindCount, ax
        ret
DivideUnwindResetCount_ ENDP

; void DivideUnwindInstall(void)
; Remembers the handler of INT 00h and puts ours in. Does nothing if
; ours is in already.
; Trashes AX.
PUBLIC DivideUnwindInstall_
IFDEF RETAL_SMALL_CODE
DivideUnwindInstall_ PROC NEAR
ELSE
DivideUnwindInstall_ PROC FAR
ENDIF
        push    ds
        push    es
        push    bx
        push    dx
        mov     ax, DGROUP
        mov     ds, ax
        cmp     Installed, 0
        jne     @@InstallDone
        pushf
        cli
        mov     ax, 3500h
        int     21h
        mov     OldDivideOff, bx
        mov     OldDivideSeg, es
        push    ds
        push    cs
        pop     ds
        mov     dx, OFFSET DivideOverflowHandler
        mov     ax, 2500h
        int     21h
        pop     ds
        popf
        mov     Installed, 1
@@InstallDone:
        pop     dx
        pop     bx
        pop     es
        pop     ds
        ret
DivideUnwindInstall_ ENDP

; void DivideUnwindShutdown(void)
; Puts the old handler of INT 00h back. Does nothing if ours is not in.
; Trashes AX.
PUBLIC DivideUnwindShutdown_
IFDEF RETAL_SMALL_CODE
DivideUnwindShutdown_ PROC NEAR
ELSE
DivideUnwindShutdown_ PROC FAR
ENDIF
        push    ds
        push    dx
        mov     ax, DGROUP
        mov     ds, ax
        cmp     Installed, 0
        je      @@ShutdownDone
        pushf
        cli
        mov     dx, OldDivideOff
        push    ds
        mov     ds, OldDivideSeg
        mov     ax, 2500h
        int     21h
        pop     ds
        popf
        mov     Installed, 0
@@ShutdownDone:
        pop     dx
        pop     ds
        ret
DivideUnwindShutdown_ ENDP

_TEXT ENDS
END
