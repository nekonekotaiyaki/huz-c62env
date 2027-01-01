;---------------------------------------------------------------------------------------------------
; File		: splash.s
; Desc		: デバッガの ROM の待ち画面と、CD から起動するときの、ロゴのあとの画面。assets/splash の絵を、imageconv（huz-c62tool）で、HuC6271 の
;             静止画（.rpic）に変換したものを、そのまま置く
;---------------------------------------------------------------------------------------------------

		.defseg	image,"text"
		.seg	image

		.globl	gSplash

		.align	4
gSplash:
		.binclude	"splash.rpic"
		.align	4
