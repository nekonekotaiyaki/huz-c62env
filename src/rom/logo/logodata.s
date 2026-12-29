;---------------------------------------------------------------------------------------------------
; File		: logodata.s
; Desc		: ロゴの動画。assets/logo/logo.apng を、movieconv（huz-c62tool）で変換したものを、そのまま置く
;---------------------------------------------------------------------------------------------------

		.defseg	image,"text"
		.seg	image

		.globl	gLogo

		.align	4
gLogo:
		.binclude	"logo.rmpv"
