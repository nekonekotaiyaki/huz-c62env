//--------------------------------------------------------------------------------------------------
// File		: text.h
// Desc		: メニューの字。HuC6270 の BG に、半透明の板と、ROM のフォントの字を描く
//--------------------------------------------------------------------------------------------------
#ifndef	__ROM_TEXT_H__
#define	__ROM_TEXT_H__

#define	TEXT_PLATE_W_MAX	(32)		// 板の大きさの上限（タイル）
#define	TEXT_PLATE_H_MAX	(3)

// 字の色
#define	TEXT_WHITE			(0)
#define	TEXT_YELLOW			(1)

void textInit(void);
void textClear(void);
void textPlate(int col, int row, int w, int h, int tile, int color, const char *text);

#endif	// __ROM_TEXT_H__
