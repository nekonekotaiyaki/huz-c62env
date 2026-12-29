//--------------------------------------------------------------------------------------------------
// File		: romfont.h
// Desc		: ROM のフォント
//--------------------------------------------------------------------------------------------------
#ifndef	__ROM_ROMFONT_H__
#define	__ROM_ROMFONT_H__

// fontset の番号
#define	FONT_KANJI16	(0)
#define	FONT_KANJI12	(1)
#define	FONT_ANK8X16	(2)
#define	FONT_ANK6X12	(3)
#define	FONT_ANK8X8		(4)
#define	FONT_ANK8X12	(5)

void fontInit(void);
unsigned char *font_adrs(int code, int fontset);

#endif	// __ROM_ROMFONT_H__
