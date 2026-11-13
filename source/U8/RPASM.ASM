; name: RPASM
; flags: /ml /m5
; replay: only
; The replay build's interrupt-side routines (W3; ultima8-portable/docs/EQUIVALENCE.md 3.3, 6a).
; Never part of the retail link.
;
; In the replay build nothing runs from a real interrupt: rp_pump (REPLAY.C) plays the timer
; and the mouse driver's event hook on the replay clock, as the port's plat_pump does. This
; module holds what that needs in assembly:
;   - the IRQ mask of INTERUPT.ASM as interupt.cpp keeps it: a bit per IRQ, no PIC;
;   - the mouse handler rp_pump calls, which enters NEWHOOK.ASM's hook as the int 33h driver did;
;   - SBDAC.ASM's DAC_update, DAC_Init, DAC_Deinit and DAC_Output as sbdac.cpp's: the sound card
;     is REPLAY.C's clock model (rp_pcm_*), never the Sound Blaster.
; INTERUPT.ASM and SBDAC.ASM include RPINT.INC and RPSBDAC.INC, which under REPLAY rename their
; own routines of those names (they stay in the image, unused) so that these take the names.
;
; Segments: none new (contract 6b). The code joins _TEXT (SBDAC.ASM's and DAC.ASM's segment,
; where DAC.ASM calls DAC_Init, DAC_Deinit and DAC_Output near); the data joins DGROUP.

	.MODEL	LARGE
	LOCALS

DMA_HALF	EQU	128		; samples in a block (sbdac.cpp)
SAMPLE_RATE	EQU	11025
BLOCKS_AHEAD	EQU	4		; blocks kept queued ahead (sbdac.cpp)

; Far routines of other segments: declared outside any segment.
	EXTRN	_rp_pcm_start:FAR
	EXTRN	_rp_pcm_queue:FAR
	EXTRN	_rp_pcm_pending:FAR
	EXTRN	_mouseHook:FAR

	.DATA

	EXTRN	_mondo:WORD
	EXTRN	_DAC_IsPaused:WORD
	; SBDAC.ASM's own data, made public under these names by RPSBDAC.INC.
	EXTRN	sbdacDmaStarted:WORD
	EXTRN	sbdacBufOffset:WORD
	EXTRN	sbdacBufSelector:WORD
	EXTRN	sbdacBufSegment:WORD
	EXTRN	sbdacDmaChannel:WORD

; interupt.cpp picMask: bit n set while the game has IRQ n masked.
picMask		dw	0

	.CODE	_TEXT

	EXTRN	_DRV_UpdateHardware:FAR
	EXTRN	sbdacOrig_Output:NEAR

; ------------------------------------------------------------------ the IRQ mask (interupt.cpp)
; Same names and convention as INTERUPT.ASM's (C, far, the IRQ a byte); every register kept.

; void disableInterrupt(char irq): picMask |= 1 << (irq & 15)
	PUBLIC	_disableInterrupt
_disableInterrupt	PROC	FAR
	push	bp
	mov	bp, sp
	push	ax
	push	cx
	mov	cl, [bp + 6]
	and	cl, 15
	mov	ax, 1
	shl	ax, cl
	or	picMask, ax
	pop	cx
	pop	ax
	pop	bp
	ret
_disableInterrupt	ENDP

; void enableInterrupt(char irq): picMask &= ~(1 << (irq & 15))
	PUBLIC	_enableInterrupt
_enableInterrupt	PROC	FAR
	push	bp
	mov	bp, sp
	push	ax
	push	cx
	mov	cl, [bp + 6]
	and	cl, 15
	mov	ax, 1
	shl	ax, cl
	not	ax
	and	picMask, ax
	pop	cx
	pop	ax
	pop	bp
	ret
_enableInterrupt	ENDP

; void sendEoi(char irq): nothing to acknowledge.
	PUBLIC	_sendEoi
_sendEoi	PROC	FAR
	ret
_sendEoi	ENDP

; unsigned char isInterruptMasked(char irq): (picMask >> (irq & 15)) & 1, in AL.
	PUBLIC	_isInterruptMasked
_isInterruptMasked	PROC	FAR
	push	bp
	mov	bp, sp
	push	cx
	mov	cl, [bp + 6]
	and	cl, 15
	mov	ax, picMask
	shr	ax, cl
	and	ax, 1
	pop	cx
	pop	bp
	ret
_isInterruptMasked	ENDP

; ------------------------------------------------------------------ the mouse (newhook.cpp)

; void far rp_mouse_hook(unsigned events, unsigned buttons, int x, int y)
; The handler rp_pump's deliverMouse calls (C, far). mouseHook is entered as the driver
; entered it: a far call with AX = events, BX = buttons, CX = x, DX = y. The hook itself
; saves every register and the flags, refuses a nested call (mouseActive), moves onto its own
; stack and runs the handlers there, as newhook.cpp's mouseHook does on the host's stack.
	PUBLIC	_rp_mouse_hook
_rp_mouse_hook	PROC	FAR
	push	bp
	mov	bp, sp
	mov	ax, [bp + 6]
	mov	bx, [bp + 8]
	mov	cx, [bp + 10]
	mov	dx, [bp + 12]
	call	_mouseHook
	pop	bp
	ret
_rp_mouse_hook	ENDP

; ------------------------------------------------------------------ the sound card (sbdac.cpp)

; unsigned char DAC_update(void)
; sbdac.cpp DAC_update:
;     mondo++;
;     if (!dmaStarted) return 0;
;     while (plat_pcm_pending() < BLOCKS_AHEAD * DMA_HALF && blocks < BLOCKS_AHEAD) {
;         before = plat_pcm_pending(); DRV_UpdateHardware(); blocks++;
;         if (plat_pcm_pending() == before) break;
;     }
;     return 0;
	PUBLIC	_DAC_update
_DAC_update	PROC	FAR
	inc	_mondo
	cmp	sbdacDmaStarted, 0
	je	@@done
	push	si
	push	di
	xor	si, si			; blocks
@@next:
	call	_rp_pcm_pending		; DX:AX
	or	dx, dx
	jne	@@out
	cmp	ax, BLOCKS_AHEAD * DMA_HALF
	jae	@@out
	cmp	si, BLOCKS_AHEAD
	jge	@@out
	mov	di, ax			; before (below 512)
	call	_DRV_UpdateHardware
	inc	si
	call	_rp_pcm_pending
	or	dx, dx
	jne	@@next
	cmp	ax, di
	jne	@@next
@@out:
	pop	di
	pop	si
@@done:
	xor	ax, ax
	ret
_DAC_update	ENDP

; int DAC_Init(void)
; Registers as SBDAC.ASM's: BX:CX = buffer offset and selector, SI = its real-mode segment,
; DI = DMA channel (AX port and DX IRQ are not used). sbdac.cpp DAC_Init: no detection, no card:
;     plat_pcm_start(SAMPLE_RATE); dmaStarted = 1; DAC_IsPaused = 0; return 0;
; The buffer is noted as SBDAC.ASM notes it, for its DAC_Output, which still fills it.
	PUBLIC	_DAC_Init
_DAC_Init	PROC	NEAR
	mov	sbdacBufOffset, bx
	mov	sbdacBufSelector, cx
	mov	sbdacBufSegment, si
	mov	sbdacDmaChannel, di
	push	es
	mov	ax, SAMPLE_RATE
	push	ax
	call	_rp_pcm_start
	pop	ax
	pop	es
	mov	sbdacDmaStarted, 1
	mov	_DAC_IsPaused, 0
	xor	ax, ax
	ret
_DAC_Init	ENDP

; void DAC_Deinit(void)
; sbdac.cpp: if (dmaStarted) { dmaStarted = 0; plat_pcm_stop(); }
	PUBLIC	_DAC_Deinit
_DAC_Deinit	PROC	NEAR
	pushf
	cmp	sbdacDmaStarted, 0
	je	@@done
	mov	sbdacDmaStarted, 0
	push	ax
	push	bx
	push	cx
	push	dx
	push	es
	xor	ax, ax
	push	ax
	call	_rp_pcm_start
	pop	ax
	pop	es
	pop	dx
	pop	cx
	pop	bx
	pop	ax
@@done:
	popf
	ret
_DAC_Deinit	ENDP

; char DAC_Output(void)
; SBDAC.ASM's DAC_Output (SI = DMA_HALF mixed samples: clips them into the buffer's next half),
; then sbdac.cpp's plat_pcm_queue(block, DMA_HALF).
	PUBLIC	_DAC_Output
_DAC_Output	PROC	NEAR
	call	near ptr sbdacOrig_Output
	push	ax
	push	bx
	push	cx
	push	dx
	push	es
	mov	ax, DMA_HALF
	push	ax
	call	_rp_pcm_queue
	pop	ax
	pop	es
	pop	dx
	pop	cx
	pop	bx
	pop	ax
	ret
_DAC_Output	ENDP

	END
