;---------------------------------------------------------------------------------------------------
; File		: image.s
; Desc		: メニューの絵。assets/menu の BMP を、imageconv（huz-c62tool）で変換したものを、そのまま置く
;
; 絵にもパレットにも、先頭に 16 バイトのヘッダーがある
;---------------------------------------------------------------------------------------------------

		.defseg	image,"text"
		.seg	image

		.globl	gMenuBg
		.globl	gMenuBgClut
		.globl	gMenuSprite
		.globl	gMenuSpriteClut

		.align	4
gMenuBg:
		.binclude	"bg.kpic"
		.align	4
gMenuBgClut:
		.binclude	"bg.clut"
		.align	4
gMenuSprite:
		.binclude	"sprite.ssg"
		.align	4
gMenuSpriteClut:
		.binclude	"sprite.clut"
