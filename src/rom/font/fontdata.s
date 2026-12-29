;---------------------------------------------------------------------------------------------------
; File		: fontdata.s
; Desc		: ROM のフォントのデータ。tools/mkfont.c が作ったファイルを、そのまま置く
;
; 並びと形式は、mkfont.c の冒頭を参照。置き場所は src/rom/LINKFILE で決める
;---------------------------------------------------------------------------------------------------

		.defseg	font,"text"
		.seg	font

		.globl	gFontKanji16
		.globl	gFontKanji12
		.globl	gFontAnk8x16
		.globl	gFontAnk6x12
		.globl	gFontAnk8x8
		.globl	gFontAnk8x12

		.align	4
gFontKanji16:
		.binclude	"kanji16.bin"
		.align	4
gFontKanji12:
		.binclude	"kanji12.bin"
		.align	4
gFontAnk8x16:
		.binclude	"ank8x16.bin"
		.align	4
gFontAnk6x12:
		.binclude	"ank6x12.bin"
		.align	4
gFontAnk8x8:
		.binclude	"ank8x8.bin"
		.align	4
gFontAnk8x12:
		.binclude	"ank8x12.bin"
