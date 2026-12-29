//--------------------------------------------------------------------------------------------------
// File		: romfont.c
// Desc		: ROM のフォント。入口 0xFFF0000C の font_adrs と、フォントの表の用意
//
// 出典: 関数の形と fontset の番号は、SDK の ROMFONT.H。文字コードの範囲（漢字は 8140H〜EBB0H、ANK は 00H〜FFH）は ROMFONT.WRI。
//       漢字 12×12 が、1行12ビットの詰めた形（1字18バイト）なのは、付属の KJDMP.BIN の読み方から
// 表（0x7F20）は、RAM にある。アプリが書き換えれば、別のフォントに差し替えられる
//--------------------------------------------------------------------------------------------------
#include "romfont.h"

#define	FONT_TABLE		((unsigned char **)0x7F20)	// fontset ごとの、先頭アドレス
#define	FONT_COUNT		(6)

#define	TRAIL_COUNT		(188)			// シフトJIS の、1バイト目1つぶんの字の数

extern unsigned char gFontKanji16[];
extern unsigned char gFontKanji12[];
extern unsigned char gFontAnk8x16[];
extern unsigned char gFontAnk6x12[];
extern unsigned char gFontAnk8x8[];
extern unsigned char gFontAnk8x12[];

static int KanjiIndex(int code);

//--------------------------------------------------------------------------------------------------
// KanjiIndex
// Desc		: シフトJIS を、フォントの並びの番号にする
// Param	: シフトJIS
// Return	: 番号。範囲の外なら -1
//--------------------------------------------------------------------------------------------------
static int KanjiIndex(int code)
{
	int lead;
	int trail;

	lead = (code >> 8) & 0xFF;
	trail = code & 0xFF;
	if (((code >> 16) != 0) || (trail < 0x40) || (trail == 0x7F) || (trail > 0xFC)) {
		return (-1);
	}
	if ((lead >= 0x81) && (lead <= 0x9F)) {
		lead -= 0x81;
	}
	else if ((lead >= 0xE0) && (lead <= 0xEB)) {
		lead -= 0xC1;
	}
	else {
		return (-1);
	}
	trail -= (trail > 0x7F) ? 0x41 : 0x40;
	return ((lead * TRAIL_COUNT) + trail);
}
//--------------------------------------------------------------------------------------------------
// fontInit
// Desc		: フォントの表を作る。起動ルーチンが、romMain の前に呼ぶ
// Param	: なし
// Return	: なし
//--------------------------------------------------------------------------------------------------
void fontInit(void)
{
	unsigned char **table;

	table = FONT_TABLE;
	table[FONT_KANJI16] = gFontKanji16;
	table[FONT_KANJI12] = gFontKanji12;
	table[FONT_ANK8X16] = gFontAnk8x16;
	table[FONT_ANK6X12] = gFontAnk6x12;
	table[FONT_ANK8X8] = gFontAnk8x8;
	table[FONT_ANK8X12] = gFontAnk8x12;
}
//--------------------------------------------------------------------------------------------------
// font_adrs
// Desc		: 字の絵のアドレスを返す。アプリが、入口 0xFFF0000C から直接呼ぶ
// Param	: 文字コード（漢字はシフトJIS、ANK は1バイト）
//			: fontset（FONT_*）
// Return	: アドレス。字がなければ 0
//--------------------------------------------------------------------------------------------------
unsigned char *font_adrs(int code, int fontset)
{
	// CAUTION: 空白（8140H）以外で絵が空の漢字は、字がないものとして 0 を返す。PC-98 の罫線と記号も、まだないので 0。
	//        : ANK は、絵が空でもアドレスを返す（KJDMP.BIN が、0 かどうかを見ていないため）

	unsigned char *top;
	unsigned char *p;
	int index;
	int size;
	int i;

	if ((fontset < 0) || (fontset >= FONT_COUNT)) {
		return (0);
	}
	top = FONT_TABLE[fontset];

	switch (fontset) {
	case FONT_ANK8X16:
		size = 16;
		break;
	case FONT_ANK6X12:
	case FONT_ANK8X12:
		size = 12;
		break;
	case FONT_ANK8X8:
		size = 8;
		break;
	default:
		size = (fontset == FONT_KANJI16) ? 32 : 18;
		index = KanjiIndex(code);
		if (index < 0) {
			return (0);
		}
		p = top + (index * size);
		if (index == 0) {
			return (p);
		}
		for (i = 0; i < size; i++) {
			if (p[i] != 0) {
				return (p);
			}
		}
		return (0);
	}
	if ((code < 0) || (code > 0xFF)) {
		return (0);
	}
	return (top + (code * size));
}
