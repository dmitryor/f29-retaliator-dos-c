.286

; The three public ways to draw a model (r_render3d.h).
;
; Drawing a mesh divides without testing that the result fits. When one does
; not, the processor calls the divide handler (i_divide.asm), which gives up
; the mesh: it puts back what is recorded here and returns to whoever asked
; for the mesh, as if it had been drawn. So SP must be recorded before the C
; body builds its frame, and the body is entered by a jump, not a call: at
; that moment SP points at the caller's return address. Do not add a push
; before the macro.
;
; In:      DX:AX = the Entity, a far pointer, which the body gets untouched
; Out:     AX = enum RendererStatus, without meaning after a divide fault
; Trashes: BX, CX, DX, ES (the #pragma aux lines in r_render3d.h)

EXTRN SavedSp:WORD
EXTRN SavedBp:WORD
EXTRN SavedSi:WORD
EXTRN SavedDi:WORD
EXTRN SavedDs:WORD

IFDEF RETAL_SMALL_CODE
EXTRN RenderDirectMesh_:NEAR
EXTRN RenderOrientedMesh_:NEAR
EXTRN RenderOrientedPlanarMesh_:NEAR
ELSE
EXTRN RenderDirectMesh_:FAR
EXTRN RenderOrientedMesh_:FAR
EXTRN RenderOrientedPlanarMesh_:FAR
ENDIF

_DATA SEGMENT WORD PUBLIC USE16 'DATA'
_DATA ENDS
DGROUP GROUP _DATA

_TEXT SEGMENT BYTE PUBLIC USE16 'CODE'
ASSUME CS:_TEXT, DS:DGROUP, SS:DGROUP

SnapshotAndJump MACRO body
        mov     word ptr ss:SavedBp, bp
        mov     word ptr ss:SavedSi, si
        mov     word ptr ss:SavedDi, di
        mov     word ptr ss:SavedDs, ds
        mov     word ptr ss:SavedSp, sp
IFDEF RETAL_SMALL_CODE
        jmp     body
ELSE
        jmp     FAR PTR body
ENDIF
        ENDM

PUBLIC RendererRenderMesh_
IFDEF RETAL_SMALL_CODE
RendererRenderMesh_ PROC NEAR
ELSE
RendererRenderMesh_ PROC FAR
ENDIF
        SnapshotAndJump RenderDirectMesh_
RendererRenderMesh_ ENDP

PUBLIC RendererRenderOrientedMesh_
IFDEF RETAL_SMALL_CODE
RendererRenderOrientedMesh_ PROC NEAR
ELSE
RendererRenderOrientedMesh_ PROC FAR
ENDIF
        SnapshotAndJump RenderOrientedMesh_
RendererRenderOrientedMesh_ ENDP

PUBLIC RendererRenderOrientedPlanarMesh_
IFDEF RETAL_SMALL_CODE
RendererRenderOrientedPlanarMesh_ PROC NEAR
ELSE
RendererRenderOrientedPlanarMesh_ PROC FAR
ENDIF
        SnapshotAndJump RenderOrientedPlanarMesh_
RendererRenderOrientedPlanarMesh_ ENDP

_TEXT ENDS
END
