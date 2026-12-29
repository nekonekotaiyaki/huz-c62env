//--------------------------------------------------------------------------------------------------
// File		: text.c
// Desc		: メニューの字。HuC6270 の BG に、半透明の板と、ROM のフォントの字を描く
//
// 板の色は黒で、BG のセロファン（video.c）で、後ろの絵が暗く見える。字は12ドットのフォント
//--------------------------------------------------------------------------------------------------
#include "text.h"
#include "romfont.h"
#include "video.h"

#define	TEXT_FONT_H			(12)		// 字の高さ
#define	TEXT_KANJI_W		(12)
#define	TEXT_ANK_W			(6)
#define	TEXT_LINE_MAX		(TEXT_PLATE_H_MAX * 8)

// 板のドットの色。0 は透明、1 は字、2 は板
#define	TEXT_COLOR_COUNT	(3)
#define	TEXT_PALETTE_COUNT	(2)
static const unsigned short sTextColors[TEXT_PALETTE_COUNT][TEXT_COLOR_COUNT] = {
	{ 0x0088, 0xF088, 0x0088 },		// TEXT_WHITE
	{ 0x0088, 0xD049, 0x0088 }		// TEXT_YELLOW
};

static int IsKanji(int c);
static int TextWidth(const unsigned char *s);
static void DrawGlyph(unsigned char bits[][TEXT_PLATE_W_MAX], int x, int y, const unsigned char *glyph, int isKanji);

//--------------------------------------------------------------------------------------------------
// IsKanji
// Desc		: シフトJIS の、2バイトの字の1バイト目か
// Param	: 文字コード
// Return	: 0 以外なら、2バイトの字
//--------------------------------------------------------------------------------------------------
static int IsKanji(int c)
{
	return (((c >= 0x81) && (c <= 0x9F)) || ((c >= 0xE0) && (c <= 0xFC)));
}
//--------------------------------------------------------------------------------------------------
// TextWidth
// Desc		: 文字列の横のドット数を数える
// Param	: 文字列（シフトJIS）
// Return	: ドット数
//--------------------------------------------------------------------------------------------------
static int TextWidth(const unsigned char *s)
{
	int width;

	width = 0;
	while (*s != 0) {
		if (IsKanji(*s) && (s[1] != 0)) {
			width += TEXT_KANJI_W;
			s += 2;
		}
		else {
			width += TEXT_ANK_W;
			s++;
		}
	}
	return (width);
}
//--------------------------------------------------------------------------------------------------
// DrawGlyph
// Desc		: 字を1つ描く
// Param	: 描く先（1ビット1ドット）
//			: X
//			: Y
//			: 字の絵。漢字は1行12ビットを詰めた形、ANK は1行1バイト
//			: 0 以外なら漢字
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void DrawGlyph(unsigned char bits[][TEXT_PLATE_W_MAX], int x, int y, const unsigned char *glyph, int isKanji)
{
	unsigned char *p;
	unsigned long line;
	int col;
	int i;

	col = x >> 3;
	for (i = 0; i < TEXT_FONT_H; i++) {

		// 左端を最上位ビットにした 24 ビットにして、ドットの端数だけ右へずらす
		if (!isKanji) {
			line = (unsigned long)glyph[i] << 16;
		}
		else if ((i & 1) == 0) {
			line = ((unsigned long)glyph[0] << 16) | ((unsigned long)(glyph[1] & 0xF0) << 8);
		}
		else {
			line = ((unsigned long)(glyph[1] & 0x0F) << 20) | ((unsigned long)glyph[2] << 12);
			glyph += 3;
		}
		line >>= (x & 7);

		p = &bits[y + i][col];
		p[0] |= (unsigned char)(line >> 16);
		if (col + 1 < TEXT_PLATE_W_MAX) {
			p[1] |= (unsigned char)(line >> 8);
		}
		if (col + 2 < TEXT_PLATE_W_MAX) {
			p[2] |= (unsigned char)line;
		}
	}
}
//--------------------------------------------------------------------------------------------------
// textInit
// Desc		: 字の色を決める
// Param	: なし
// Return	: なし
//--------------------------------------------------------------------------------------------------
void textInit(void)
{
	int i;

	for (i = 0; i < TEXT_PALETTE_COUNT; i++) {
		videoPalette(VIDEO_PAL_BG + (i * 16), sTextColors[i], TEXT_COLOR_COUNT);
	}
}
//--------------------------------------------------------------------------------------------------
// textClear
// Desc		: 板を全部消す
// Param	: なし
// Return	: なし
//--------------------------------------------------------------------------------------------------
void textClear(void)
{
	videoVramFill(VIDEO_VRAM_BAT, VIDEO_VRAM_TILE >> 4, VIDEO_BAT_W * VIDEO_BAT_H);
}
//--------------------------------------------------------------------------------------------------
// textPlate
// Desc		: 板を1枚描いて、真ん中に字を入れる。入りきらない字は、描かない
// Param	: 左上の位置（タイル）
//			:
//			: 大きさ（タイル。TEXT_PLATE_*_MAX まで）
//			:
//			: 使うタイルの先頭の番号（VIDEO_VRAM_TILE が 0。0 は、字のない所が使っている）
//			: 字の色（TEXT_WHITE など）
//			: 文字列（シフトJIS）
// Return	: なし
//--------------------------------------------------------------------------------------------------
void textPlate(int col, int row, int w, int h, int tile, int color, const char *text)
{
	unsigned char bits[TEXT_LINE_MAX][TEXT_PLATE_W_MAX];
	unsigned short data[16];
	const unsigned char *s;
	unsigned char *glyph;
	int isKanji;
	int width;
	int x;
	int y;
	int i;

	for (y = 0; y < h * 8; y++) {
		for (x = 0; x < w; x++) {
			bits[y][x] = 0;
		}
	}

	s = (const unsigned char *)text;
	x = ((w * 8) - TextWidth(s)) >> 1;
	x = (x < 0) ? 0 : x;
	y = ((h * 8) - TEXT_FONT_H) >> 1;
	while (*s != 0) {
		isKanji = IsKanji(*s) && (s[1] != 0);
		width = isKanji ? TEXT_KANJI_W : TEXT_ANK_W;
		if (x + width > w * 8) {
			break;
		}
		if (isKanji) {
			glyph = font_adrs((s[0] << 8) | s[1], FONT_KANJI12);
			s += 2;
		}
		else {
			glyph = font_adrs(s[0], FONT_ANK6X12);
			s++;
		}
		if (glyph != 0) {
			DrawGlyph(bits, x, y, glyph, isKanji);
		}
		x += width;
	}

	// タイルにする。字は色1、ほかは色2
	for (y = 0; y < h; y++) {
		for (x = 0; x < w; x++) {
			for (i = 0; i < 8; i++) {
				width = bits[(y * 8) + i][x];
				data[i] = (unsigned short)(((~width & 0xFF) << 8) | width);
				data[8 + i] = 0;
			}
			videoVram(VIDEO_VRAM_TILE + (tile * 16), data, 16);
			data[0] = (unsigned short)(((VIDEO_VRAM_TILE >> 4) + tile) | (color << 12));
			videoVram(VIDEO_VRAM_BAT + ((row + y) * VIDEO_BAT_W) + col + x, data, 1);
			tile++;
		}
	}
}
