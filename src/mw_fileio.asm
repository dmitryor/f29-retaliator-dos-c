.286

; DOS's file functions for C (src/i_dos.h says what they do). A result of 0 in
; AX means that it worked, and anything else is DOS's error code. mw_lseek
; differs.
;
; Assembled twice, with near calls for the game (RETAL_SMALL_CODE) and with far
; ones for the tests. The arguments are in registers as Open Watcom's __watcall
; has them. mw_dos_read and mw_dos_write have one too many for that, and take
; it from the stack. It is at this distance from BP, behind the saved BP and
; the return address.
IFDEF RETAL_SMALL_CODE
DOS_FILE_STACK_ARGUMENT EQU 4
ELSE
DOS_FILE_STACK_ARGUMENT EQU 6
ENDIF

_TEXT SEGMENT BYTE PUBLIC USE16 'CODE'
ASSUME CS:_TEXT

; unsigned mw_dos_open(const char *path, unsigned mode, int *handle)
; In:  AX = path, DL = mode, BX = where to store the handle
; Out: AX = 0 or the error. The handle is stored only if there is none.
; Trashes DX.
PUBLIC mw_dos_open_
IFDEF RETAL_SMALL_CODE
mw_dos_open_ PROC NEAR
ELSE
mw_dos_open_ PROC FAR
ENDIF
        push    cx
        mov     cx, dx
        mov     dx, ax
        mov     al, cl
        mov     ah, 3dh
        int     21h
        jc      short DosOpenDone
        mov     [bx], ax
        xor     ax, ax
DosOpenDone:
        pop     cx
        ret
mw_dos_open_ ENDP

; unsigned mw_dos_creat(const char *path, unsigned attr, int *handle)
; In:  AX = path, DX = attributes, BX = where to store the handle
; Out: AX = 0 or the error. The handle is stored only if there is none.
; Trashes DX.
PUBLIC mw_dos_creat_
IFDEF RETAL_SMALL_CODE
mw_dos_creat_ PROC NEAR
ELSE
mw_dos_creat_ PROC FAR
ENDIF
        push    cx
        mov     cx, dx
        mov     dx, ax
        mov     ah, 3ch
        int     21h
        jc      short DosCreateDone
        mov     [bx], ax
        xor     ax, ax
DosCreateDone:
        pop     cx
        ret
mw_dos_creat_ ENDP

; unsigned mw_dos_read(int handle, void far *buffer, unsigned count,
;                      unsigned *bytes)
; In:  AX = handle, CX:BX = buffer, DX = count
;      on the stack: where to store the number of bytes read. RET 2 removes it.
; Out: AX = 0 or the error. The number is stored only if there is none.
; Trashes BX, CX, DX.
PUBLIC mw_dos_read_
IFDEF RETAL_SMALL_CODE
mw_dos_read_ PROC NEAR
ELSE
mw_dos_read_ PROC FAR
ENDIF
        push    bp
        mov     bp, sp
        push    ds
        mov     ds, cx
        mov     cx, dx
        mov     dx, bx
        mov     bx, ax
        mov     ah, 3fh
        int     21h
        pop     ds
        jc      short DosReadDone
        mov     bx, [bp + DOS_FILE_STACK_ARGUMENT]
        mov     [bx], ax
        xor     ax, ax
DosReadDone:
        pop     bp
        ret     2
mw_dos_read_ ENDP

; unsigned mw_dos_write(int handle, const void far *buffer, unsigned count,
;                       unsigned *bytes)
; In:  AX = handle, CX:BX = bytes to write, DX = count. With a count of 0 DOS
;      cuts the file off at its current position.
;      on the stack: where to store the number of bytes written. RET 2 removes
;      it.
; Out: AX = 0 or the error. The number is stored only if there is none.
; Trashes BX, CX, DX.
PUBLIC mw_dos_write_
IFDEF RETAL_SMALL_CODE
mw_dos_write_ PROC NEAR
ELSE
mw_dos_write_ PROC FAR
ENDIF
        push    bp
        mov     bp, sp
        push    ds
        mov     ds, cx
        mov     cx, dx
        mov     dx, bx
        mov     bx, ax
        mov     ah, 40h
        int     21h
        pop     ds
        jc      short DosWriteDone
        mov     bx, [bp + DOS_FILE_STACK_ARGUMENT]
        mov     [bx], ax
        xor     ax, ax
DosWriteDone:
        pop     bp
        ret     2
mw_dos_write_ ENDP

; unsigned mw_dos_close(int handle)
; In:  AX = handle
; Out: AX = 0 or the error
; Keeps all other registers.
PUBLIC mw_dos_close_
IFDEF RETAL_SMALL_CODE
mw_dos_close_ PROC NEAR
ELSE
mw_dos_close_ PROC FAR
ENDIF
        push    bx
        mov     bx, ax
        mov     ah, 3eh
        int     21h
        jc      short DosCloseDone
        xor     ax, ax
DosCloseDone:
        pop     bx
        ret
mw_dos_close_ ENDP

; long mw_lseek(int handle, long offset, enum MwSeekOrigin origin)
; In:  AX = handle, CX:BX = offset, DX = origin (0 start, 1 here, 2 end)
; Out: DX:AX = the new position, or -1 if there was an error
; Trashes BX.
PUBLIC mw_lseek_
IFDEF RETAL_SMALL_CODE
mw_lseek_ PROC NEAR
ELSE
mw_lseek_ PROC FAR
ENDIF
        push    si
        push    di
        mov     si, ax
        mov     di, dx
        mov     dx, bx
        mov     bx, si
        mov     ax, di
        mov     ah, 42h
        int     21h
        jnc     short DosSeekDone
        mov     ax, -1
        mov     dx, ax
DosSeekDone:
        pop     di
        pop     si
        ret
mw_lseek_ ENDP

_TEXT ENDS
END
