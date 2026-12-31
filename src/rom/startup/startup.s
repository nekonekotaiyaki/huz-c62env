;---------------------------------------------------------------------------------------------------
; File		: startup.s
; Desc		: ROM の入口表、起動ルーチン、リセットベクタ
;
; 外から見える約束（アドレス、レジスタの値）は docs/rom-design.md の 3、4 節に合わせる。コードは独自に書いたもの。
; 置き場所は src/rom/LINKFILE で決める
;
; 【まだないもの】
;   - 入口 0x08（PIO の BIOS）の、キー入力と、バイト単位の送受信（12〜17）。何もしないで 0 を返す
;   - リセット直後の下準備（KING、システム領域の 0x7F40）
;   - 二重例外の区別（例外や割り込みの処理中に、例外が起きたとき）。NMI と同じハンドラに来るので、キーブレークに見える
;   - 初期値のある変数の、ROM から RAM へのコピー（huzlk が ROM アドレスの指定に対応していないため。
;     ROM の C では、書き換える変数に初期値を付けないこと）
; 【CAUTION】
;   - C の変数（bseg）は、IPL ROM の作業領域 0x7F00〜0x7F1F（32バイト）に置く。アプリの RAM を壊さないため。
;     超えると、huzlk がエラーにする
;   - gp は実機の ROM と同じ値にしたが、この ROM の C は near 変数を使わないので、今は意味を持たない
;   - 止まったプログラムのレジスタの並び（CTX+$80 以降）は、$90（PSW）、$94（PIR）、$A4（PC）だけが、
;     実機のドライバと ROM の動きからの確認。ほかは推測
;   - 割り込みベクタの表は、アプリが jr 命令を書く（vlib の set_irq_vector の動きから）。ROM は、レベル n の割り込みで
;     VEC_TABLE + (15 - n) * 4 へ飛ぶだけで、レジスタは変えない。ハンドラが reti で戻る。
;     アプリが書く前の中身（reti）は、推測。割り込みの原因が消えないので、許可したままだと、割り込みを繰り返す
;   - 表の9番目（0x7FE4）には、SDK のスタートアップの exit が飛んでくる。実機の動きは分からないので、stop で待つ
;   - PIO の BIOS は、リクエストのやり取りが終わるまで、PSW の NP を 1 にして、NMI（ホストのブレーク）を待たせる。途中で止まると、
;     止まった理由の1バイトが、データの中に混ざるため。実機の ROM がどうしているかは、分からない。
;     ホストが受け取らないと、終わるまでブレークも割り込みも効かない
;   - 例外（trap、0 除算など）では、NMI と同じように止まって、モニタに入る。置く PC は、CPU が EIPC に残したまま
;     （trap は次の命令、0 除算と未定義命令は、その命令）。trap のあとの PC を 2 戻すのは、ホストの仕事（FXDB がそうしている）
;   - 作業領域のうち、0x7EA8〜0x7EAF は、この ROM が使う。0x7EB0 からの2バイトは、huzdb が使う
;---------------------------------------------------------------------------------------------------

ROM_PSW			.equ	$1000			; 割り込み禁止
ROM_SP_HI		.equ	$20				; sp = 0x200000（RAM の終わり）
ROM_CHCW_CLR	.equ	$10001			; 命令キャッシュを消す（実機の ROM と同じ値）
ROM_CHCW_ON		.equ	2				; 命令キャッシュを使う

ROM_PSW_NP		.equ	$8000			; PSW の NP（ビット15）

BIOS_PIO		.equ	$1B				; BIOS の分類（rg0）。0〜$1A はファイルシステムの関数の番号、$1B は PIO
BIOS_MAX		.equ	18				; PIO の BIOS の機能番号（rg1）の最大

MEM_END			.equ	$7F5C			; メモリの終わりのアドレスを置く所

WAIT_LOOP_OFF	.equ	2				; 時間待ちの1単位の、ループの回数（実機の ROM と同じ値）。0 にすると、アプリが止まる
WAIT_LOOP_ON	.equ	3

VEC_TABLE		.equ	$7FC0			; 割り込みベクタの表。4バイトの jr 命令が並ぶ
VEC_COUNT		.equ	16
JR_CODE			.equ	$A800			; jr 命令の上位16ビット（変位の上位10ビットは 0）
JR_VEC_DISP		.equ	$81FC			; レベル 0 の、表（VEC_TABLE + 15 * 4）までの変位。レベルが1つ上がると、20 減る
VEC_INT_COUNT	.equ	8				; 先頭から、割り込みレベル F、E、…、8

CTX			.equ	$7E00				; 止まったプログラムのレジスタの置き場所（0xA8 バイト。monitor.c と合わせる）
CTX_EIPC	.equ	$7E80
CTX_EIPSW	.equ	$7E84
CTX_FEPC	.equ	$7E88
CTX_FEPSW	.equ	$7E8C
CTX_PSW		.equ	$7E90
CTX_PIR		.equ	$7E94
CTX_TKCW	.equ	$7E98
CTX_CHCW	.equ	$7E9C
CTX_ADTRE	.equ	$7EA0
CTX_PC		.equ	$7EA4
EXC_RG0		.equ	$7EA8				; 例外の入口で、rg0 をよけておく所
EXC_FLAG	.equ	$7EAC				; 0 なら NMI、0 以外なら例外で止まった

		.defseg	entry,"text"
		.defseg	intvec,"text"
		.defseg	except,"text"
		.defseg	nmi,"text"
		.defseg	reset,"text"

;---------------------------------------------------------------------------------------------------
; 入口表（0xFFF00000）。アプリは、このアドレスを直接呼ぶ。並びと間隔（4バイト）を変えないこと
;---------------------------------------------------------------------------------------------------
		.seg	entry
		jr	boot0				; +0x00 起動（引数 0）。リセットもここへ来る
		jr	boot1				; +0x04 起動（引数 1）
		jr	bios				; +0x08 BIOS（rg0 = 分類、引数は ra0〜）
		jr	font_adrs			; +0x0C unsigned char *font_adrs(int code, int fontset)。romfont.c
		.dw	0,0,0				; +0x10 使い道は未確認（まだ、値を入れていない）
		.dh	WAIT_LOOP_OFF		; +0x1C 時間待ちのループの回数。命令キャッシュを使わないとき
		.dh	WAIT_LOOP_ON		; +0x1E 同じ。命令キャッシュを使うとき

;---------------------------------------------------------------------------------------------------
; 起動ルーチン。レジスタを決めて、bseg を 0 で埋めてから、C の romMain(引数) を呼ぶ
;---------------------------------------------------------------------------------------------------
		.seg	cseg
		.globl	romMain
		.globl	fontInit
		.globl	font_adrs
		.globl	monitor
		.globl	_Sbseg
		.globl	_Ebseg

boot0:
		mov	#0,rs0
		br	boot
boot1:
		mov	#1,rs0
boot:
		mov	#ROM_PSW,rg0
		ldsr	rg0,psw
		movhi	#ROM_SP_HI,zero,sp
		movea	#$8000,sp,gp			; gp = 0x1F8000

		ldsr	zero,chcw
		mov	#ROM_CHCW_CLR,rg0
		ldsr	rg0,chcw
		ldsr	zero,chcw
		mov	#ROM_CHCW_ON,rg0
		ldsr	rg0,chcw

		lea	_Sbseg,rg0
		lea	_Ebseg,rg1
		br	bss_check
bss_loop:
		st.w	zero,0(rg0)
		add	#4,rg0
bss_check:
		cmp	rg1,rg0
		blo	bss_loop

		; 割り込みベクタの表
		lea	vec_default,rg0
		ld.w	0(rg0),rg2
		movea	#VEC_TABLE,zero,rg0
		mov	#VEC_INT_COUNT,rg1
vec_loop1:
		st.w	rg2,0(rg0)
		add	#4,rg0
		add	#-1,rg1
		bne	vec_loop1

		mov	#VEC_COUNT-VEC_INT_COUNT,rg1
vec_loop2:
		lea	stop,rg2			; jr stop を作る（上位16ビットが先）
		sub	rg0,rg2
		st.h	rg2,2(rg0)
		shr	#16,rg2
		andi	#$3FF,rg2,rg2
		ori	#JR_CODE,rg2,rg2
		st.h	rg2,0(rg0)
		add	#4,rg0
		add	#-1,rg1
		bne	vec_loop2

		; メモリの終わり。FILELIB.TXT の例では、この値 + 1 を、ヒープの終わり（使わない最初の番地）として渡す
		movhi	#ROM_SP_HI,zero,rg0
		add	#-1,rg0
		st.w	rg0,MEM_END(zero)

		jal	fontInit			; フォントの表（0x7F20）
		mov	rs0,ra0
		jal	romMain
stop:
		br	stop				; ホストが NMI で止めるまで、ここで待つ

;---------------------------------------------------------------------------------------------------
; 割り込みベクタの表の、最初の中身
;---------------------------------------------------------------------------------------------------
		.align	4
vec_default:
		reti
		reti

;---------------------------------------------------------------------------------------------------
; 例外（trap、0 除算、未定義命令、浮動小数点演算、アドレストラップ）。NP を 1 にして、NMI で止まったのと同じ形に
; してから、下の nmi_save に合流する。NP を 1 にする前に NMI が来ても壊れないように、rg0 は CTX ではない所によける
;---------------------------------------------------------------------------------------------------
exc_entry:
		st.w	rg0,EXC_RG0(zero)
		stsr	psw,rg0
		ori	#ROM_PSW_NP,rg0,rg0
		ldsr	rg0,psw
		st.w	rg0,EXC_FLAG(zero)		; NP を立てた PSW なので、0 ではない
		stsr	eipc,rg0
		ldsr	rg0,fepc
		stsr	eipsw,rg0
		ldsr	rg0,fepsw
		ld.w	EXC_RG0(zero),rg0
		br	nmi_save

;---------------------------------------------------------------------------------------------------
; NMI（ホストのブレーク）。動いていたプログラムのレジスタを CTX に置いて、C の monitor(例外か, ecr) を呼ぶ。
; monitor から戻ったら、CTX のレジスタに戻して再開する（ホストが CTX の PC を書き換えれば、そこから動く）。
; NMI の処理中（PSW の NP=1）は、次の NMI は受け付けられないので、モニタの中では止まらない
;---------------------------------------------------------------------------------------------------
nmi_entry:
		st.w	zero,EXC_FLAG(zero)
nmi_save:
		st.w	at,CTX+$04(zero)
		st.w	hsp,CTX+$08(zero)
		st.w	sp,CTX+$0C(zero)
		st.w	gp,CTX+$10(zero)
		st.w	tp,CTX+$14(zero)
		st.w	ra0,CTX+$18(zero)
		st.w	ra1,CTX+$1C(zero)
		st.w	ra2,CTX+$20(zero)
		st.w	ra3,CTX+$24(zero)
		st.w	rg0,CTX+$28(zero)
		st.w	rg1,CTX+$2C(zero)
		st.w	rg2,CTX+$30(zero)
		st.w	rg3,CTX+$34(zero)
		st.w	rg4,CTX+$38(zero)
		st.w	rg5,CTX+$3C(zero)
		st.w	rg6,CTX+$40(zero)
		st.w	rg7,CTX+$44(zero)
		st.w	rg8,CTX+$48(zero)
		st.w	rg9,CTX+$4C(zero)
		st.w	rs0,CTX+$50(zero)
		st.w	rs1,CTX+$54(zero)
		st.w	rs2,CTX+$58(zero)
		st.w	rs3,CTX+$5C(zero)
		st.w	rs4,CTX+$60(zero)
		st.w	rs5,CTX+$64(zero)
		st.w	rs6,CTX+$68(zero)
		st.w	rs7,CTX+$6C(zero)
		st.w	rs8,CTX+$70(zero)
		st.w	rs9,CTX+$74(zero)
		st.w	ut,CTX+$78(zero)
		st.w	link,CTX+$7C(zero)
		st.w	zero,CTX(zero)
		stsr	eipc,rg0
		st.w	rg0,CTX_EIPC(zero)
		stsr	eipsw,rg0
		st.w	rg0,CTX_EIPSW(zero)
		stsr	fepc,rg0
		st.w	rg0,CTX_FEPC(zero)
		st.w	rg0,CTX_PC(zero)
		stsr	fepsw,rg0
		st.w	rg0,CTX_FEPSW(zero)
		st.w	rg0,CTX_PSW(zero)
		stsr	pir,rg0
		st.w	rg0,CTX_PIR(zero)
		stsr	tkcw,rg0
		st.w	rg0,CTX_TKCW(zero)
		stsr	chcw,rg0
		st.w	rg0,CTX_CHCW(zero)
		stsr	adtre,rg0
		st.w	rg0,CTX_ADTRE(zero)

		movhi	#ROM_SP_HI,zero,sp
		movea	#$8000,sp,gp
		ld.w	EXC_FLAG(zero),ra0
		stsr	ecr,ra1
		jal	monitor

		ldsr	zero,chcw			; ホストがコードを書き換えたかもしれないので、命令キャッシュを消す
		mov	#ROM_CHCW_CLR,rg0
		ldsr	rg0,chcw
		ldsr	zero,chcw
		ld.w	CTX_CHCW(zero),rg0
		ldsr	rg0,chcw
		ld.w	CTX_ADTRE(zero),rg0
		ldsr	rg0,adtre
		ld.w	CTX_EIPC(zero),rg0
		ldsr	rg0,eipc
		ld.w	CTX_EIPSW(zero),rg0
		ldsr	rg0,eipsw
		ld.w	CTX_PC(zero),rg0
		ldsr	rg0,fepc
		ld.w	CTX_PSW(zero),rg0
		ldsr	rg0,fepsw
		ld.w	CTX+$08(zero),hsp
		ld.w	CTX+$0C(zero),sp
		ld.w	CTX+$10(zero),gp
		ld.w	CTX+$14(zero),tp
		ld.w	CTX+$18(zero),ra0
		ld.w	CTX+$1C(zero),ra1
		ld.w	CTX+$20(zero),ra2
		ld.w	CTX+$24(zero),ra3
		ld.w	CTX+$28(zero),rg0
		ld.w	CTX+$2C(zero),rg1
		ld.w	CTX+$30(zero),rg2
		ld.w	CTX+$34(zero),rg3
		ld.w	CTX+$38(zero),rg4
		ld.w	CTX+$3C(zero),rg5
		ld.w	CTX+$40(zero),rg6
		ld.w	CTX+$44(zero),rg7
		ld.w	CTX+$48(zero),rg8
		ld.w	CTX+$4C(zero),rg9
		ld.w	CTX+$50(zero),rs0
		ld.w	CTX+$54(zero),rs1
		ld.w	CTX+$58(zero),rs2
		ld.w	CTX+$5C(zero),rs3
		ld.w	CTX+$60(zero),rs4
		ld.w	CTX+$64(zero),rs5
		ld.w	CTX+$68(zero),rs6
		ld.w	CTX+$6C(zero),rs7
		ld.w	CTX+$70(zero),rs8
		ld.w	CTX+$74(zero),rs9
		ld.w	CTX+$78(zero),ut
		ld.w	CTX+$7C(zero),link
		ld.w	CTX+$04(zero),at
		reti					; NP=1 なので、FEPC、FEPSW に戻る

;---------------------------------------------------------------------------------------------------
; BIOS。rg0 で分ける。FILELIB.A は、関数の番号（0〜$1A）を入れて来る。PIOLIB.A は、どの関数も $1B。
; ファイルシステムの中身は C（fsys/）。gp は、FILELIB.A の中の作業領域を指している（fsglue.s）ので、変えずに渡す
;---------------------------------------------------------------------------------------------------
		.globl	fsys_init
		.globl	fsys_mount
		.globl	fsys_ctrl
		.globl	fsys_getfsys
		.globl	fsys_format
		.globl	fsys_diskfree
		.globl	fsys_getblocks
		.globl	fsys_open
		.globl	fsys_read
		.globl	fsys_write
		.globl	fsys_seek
		.globl	fsys_htime
		.globl	fsys_close
		.globl	fsys_delete
		.globl	fsys_rename
		.globl	fsys_mkdir
		.globl	fsys_rmdir
		.globl	fsys_chdir
		.globl	fsys_curdir
		.globl	fsys_ffiles
		.globl	fsys_nfiles
		.globl	fsys_efiles
		.globl	fsys_datetime
		.globl	fsys_m_init
		.globl	fsys_malloc
		.globl	fsys_free
		.globl	fsys_setblock
		.globl	bios

bios:
		movea	#BIOS_PIO,zero,rg2
		cmp	rg2,rg0
		be	pio_bios
		bh	bios_none
		lea	fsys_table,rg2
		shl	#2,rg0
		add	rg0,rg2
		ld.w	0(rg2),rg2
		jmp	rg2
bios_none:
		mov	#0,rg0				; 知らない分類。no_func は、遠くて br が届かない
		jmp	link

		.align	4
fsys_table:
		.dw	fsys_init		; 0
		.dw	fsys_mount		; 1
		.dw	fsys_ctrl		; 2
		.dw	fsys_getfsys		; 3
		.dw	fsys_format		; 4
		.dw	fsys_diskfree		; 5
		.dw	fsys_getblocks		; 6
		.dw	fsys_open		; 7
		.dw	fsys_read		; 8
		.dw	fsys_write		; 9
		.dw	fsys_seek		; 10
		.dw	fsys_htime		; 11
		.dw	fsys_close		; 12
		.dw	fsys_delete		; 13
		.dw	fsys_rename		; 14
		.dw	fsys_mkdir		; 15
		.dw	fsys_rmdir		; 16
		.dw	fsys_chdir		; 17
		.dw	fsys_curdir		; 18
		.dw	fsys_ffiles		; 19
		.dw	fsys_nfiles		; 20
		.dw	fsys_efiles		; 21
		.dw	fsys_datetime		; 22
		.dw	fsys_m_init		; 23
		.dw	fsys_malloc		; 24
		.dw	fsys_free		; 25
		.dw	fsys_setblock		; 26

;---------------------------------------------------------------------------------------------------
; PIO の BIOS。rg1 の番号で分ける。中身は C（piobios.c）
;---------------------------------------------------------------------------------------------------
		.globl	biosPutChar
		.globl	biosPutStr
		.globl	biosFOpen
		.globl	biosFClose
		.globl	biosFRead
		.globl	biosFWrite
		.globl	biosFSeek
		.globl	biosGetError

pio_bios:
		cmp	#BIOS_MAX,rg1
		bh	no_func
		lea	bios_table,rg2
		shl	#2,rg1
		add	rg1,rg2
		ld.w	0(rg2),rg1
bios_call:
		add	#-8,sp
		st.w	link,4(sp)
		stsr	psw,rg2
		st.w	rg2,0(sp)
		ori	#ROM_PSW_NP,rg2,rg2		; やり取りが終わるまで、NMI を待たせる
		ldsr	rg2,psw
		jal	bios_jump
		ld.w	0(sp),rg2
		ldsr	rg2,psw
		ld.w	4(sp),link
		add	#8,sp
		jmp	link
bios_jump:
		jmp	rg1

		.align	4
bios_table:
		.dw	no_func				; 0  pio_sendchk（0 = 送れる）
		.dw	no_func				; 1  pio_recvchk
		.dw	no_func				; 2
		.dw	no_func				; 3
		.dw	no_func				; 4
		.dw	biosFWrite			; 5  pio_fwrite
		.dw	biosFRead			; 6  pio_fread
		.dw	biosFSeek			; 7  pio_fseek
		.dw	biosFOpen			; 8  pio_fopen
		.dw	biosFClose			; 9  pio_fclose
		.dw	biosPutChar			; 10 pio_putchar
		.dw	biosPutStr			; 11 pio_putstr
		.dw	no_func				; 12 pio_getchar
		.dw	no_func				; 13 pio_recvbyte
		.dw	no_func				; 14 pio_recvword
		.dw	no_func				; 15 pio_sendbyte
		.dw	no_func				; 16 pio_sendword
		.dw	no_func				; 17 pio_sendstrings
		.dw	biosGetError		; 18 pio_geterror

;---------------------------------------------------------------------------------------------------
; まだない機能。0（NULL）を返す
;---------------------------------------------------------------------------------------------------
no_func:
		mov	#0,rg0
		jmp	link

;---------------------------------------------------------------------------------------------------
; 割り込みのハンドラ（0xFFFFFE00 + レベル * 16）。表へ飛ぶだけ。アドレスは32ビットで一周するので、jr で届く。
; huzlk が、番地を直接書いた jr に対応していないので、命令を数値で書く
;---------------------------------------------------------------------------------------------------
		.seg	intvec
		.dh	JR_CODE,JR_VEC_DISP-0*20	; レベル 0
		.space	12,$ff
		.dh	JR_CODE,JR_VEC_DISP-1*20	; レベル 1
		.space	12,$ff
		.dh	JR_CODE,JR_VEC_DISP-2*20	; レベル 2
		.space	12,$ff
		.dh	JR_CODE,JR_VEC_DISP-3*20	; レベル 3
		.space	12,$ff
		.dh	JR_CODE,JR_VEC_DISP-4*20	; レベル 4
		.space	12,$ff
		.dh	JR_CODE,JR_VEC_DISP-5*20	; レベル 5
		.space	12,$ff
		.dh	JR_CODE,JR_VEC_DISP-6*20	; レベル 6
		.space	12,$ff
		.dh	JR_CODE,JR_VEC_DISP-7*20	; レベル 7
		.space	12,$ff
		.dh	JR_CODE,JR_VEC_DISP-8*20	; レベル 8
		.space	12,$ff
		.dh	JR_CODE,JR_VEC_DISP-9*20	; レベル 9
		.space	12,$ff
		.dh	JR_CODE,JR_VEC_DISP-10*20	; レベル A
		.space	12,$ff
		.dh	JR_CODE,JR_VEC_DISP-11*20	; レベル B
		.space	12,$ff
		.dh	JR_CODE,JR_VEC_DISP-12*20	; レベル C
		.space	12,$ff
		.dh	JR_CODE,JR_VEC_DISP-13*20	; レベル D
		.space	12,$ff
		.dh	JR_CODE,JR_VEC_DISP-14*20	; レベル E
		.space	12,$ff
		.dh	JR_CODE,JR_VEC_DISP-15*20	; レベル F
		.space	12,$ff

;---------------------------------------------------------------------------------------------------
; 例外のハンドラ（0xFFFFFF60〜0xFFFFFFCF）。どれも同じ所へ飛ぶ。何の例外かは、ecr で分ける（monitor.c）
;---------------------------------------------------------------------------------------------------
		.seg	except
		jr	exc_entry			; 0xFFFFFF60 浮動小数点演算
		.space	28,$ff
		jr	exc_entry			; 0xFFFFFF80 0 除算
		.space	12,$ff
		jr	exc_entry			; 0xFFFFFF90 未定義命令
		.space	12,$ff
		jr	exc_entry			; 0xFFFFFFA0 trap $00〜$0F
		.space	12,$ff
		jr	exc_entry			; 0xFFFFFFB0 trap $10〜$1F
		.space	12,$ff
		jr	exc_entry			; 0xFFFFFFC0 アドレストラップ
		.space	12,$ff

;---------------------------------------------------------------------------------------------------
; NMI のハンドラ（0xFFFFFFD0）。16バイト
;---------------------------------------------------------------------------------------------------
		.seg	nmi
		jr	nmi_entry
		.space	12,$ff

;---------------------------------------------------------------------------------------------------
; リセットベクタ（0xFFFFFFF0）。ROM の最後の16バイト。残りは消去状態（0xFF）と同じ値で埋める
;---------------------------------------------------------------------------------------------------
		.seg	reset
		jr	boot0
		.space	12,$ff
