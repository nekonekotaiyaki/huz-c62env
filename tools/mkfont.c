//--------------------------------------------------------------------------------------------------
// File		: mkfont.c
// Desc		: third_party/fonts の BDF から、ROM のフォントのデータを作る。tools/build_rom.sh が使う
//
// 使い方: mkfont フォントのフォルダー 出力のフォルダー
//
// 出力と形式（1ビットが1ドット。左のドットが、最上位ビット）
//   kanji16.bin   漢字 16×16。1行2バイト、1字32バイト
//   kanji12.bin   漢字 12×12。1行12ビットを、すき間なく詰める（2行で3バイト）。1字18バイト
//   ank8x16.bin   ANK 8×16。1行1バイト
//   ank6x12.bin   ANK 6×12。1行1バイト。左に寄せる
//   ank8x8.bin    ANK 8×8。1行1バイト
//   ank8x12.bin   ANK 8×12。1行1バイト
// 漢字は、シフトJIS の 8140H〜EBFCH を順に並べる（2バイト目の 7FH と FDH〜FFH は、詰める）。ANK は 00H〜FFH。
// 字がないところは、0 で埋める
//
// 【まだないもの】PC-98 の罫線と記号
//--------------------------------------------------------------------------------------------------
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define	LEAD_COUNT		(43)			// 81H〜9FH、E0H〜EBH
#define	TRAIL_COUNT		(188)			// 40H〜7EH、80H〜FCH
#define	KANJI_COUNT		(LEAD_COUNT * TRAIL_COUNT)
#define	ANK_COUNT		(256)
#define	CODE_COUNT		(0x10000)
#define	LINE_MAX_SIZE	(1024)
#define	PATH_MAX_SIZE	(1024)

// 1つの BDF。字の絵は、枠の左上に合わせて、1行を16ビットで持つ
typedef struct {
	unsigned short	(*rows)[16];		// [文字コード][行]
	unsigned char	*exist;
} BDF;

static const char *gSrcDir;
static const char *gDestDir;

//--------------------------------------------------------------------------------------------------
// Fail
// Desc		: エラーを表示して終わる
// Param	: 説明
//			: 名前
// Return	: なし（戻らない）
//--------------------------------------------------------------------------------------------------
static void Fail(const char *text, const char *name)
{
	fprintf(stderr, "mkfont: %s: %s\n", text, name);
	exit(1);
}
//--------------------------------------------------------------------------------------------------
// LoadBdf
// Desc		: BDF を読む
// Param	: 出力先
//			: フォントのフォルダーからのパス
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void LoadBdf(BDF *bdf, const char *name)
{
	char path[PATH_MAX_SIZE], line[LINE_MAX_SIZE];
	int boxW = 0, boxH = 0, boxX = 0, boxY = 0;
	int code = -1, w = 0, h = 0, x = 0, y = 0, row = -1;
	int count = 0;

	snprintf(path, sizeof(path), "%s/%s", gSrcDir, name);
	FILE *fp = fopen(path, "r");
	if (!fp) {
		Fail("開けません", path);
	}
	bdf->rows = calloc(CODE_COUNT, sizeof(*bdf->rows));
	bdf->exist = calloc(CODE_COUNT, 1);
	if (!bdf->rows || !bdf->exist) {
		Fail("メモリが足りません", path);
	}

	while (fgets(line, sizeof(line), fp)) {
		if (strncmp(line, "ENDCHAR", 7) == 0) {
			row = -1;
			code = -1;
		}
		else if (row >= 0) {

			// 枠の中の位置に置く。上の端は、枠と字の高さ、下へのずれから決まる
			int top = (boxH + boxY) - (h + y) + row;
			int bytes = (w + 7) / 8;
			unsigned long bits = strtoul(line, NULL, 16);
			bits = (bytes == 1) ? (bits << 8) : bits;
			if ((code >= 0) && (code < CODE_COUNT) && (top >= 0) && (top < 16)) {
				bdf->rows[code][top] = (unsigned short)(bits >> (x - boxX));
			}
			row++;
		}
		else if (sscanf(line, "FONTBOUNDINGBOX %d %d %d %d", &boxW, &boxH, &boxX, &boxY) == 4) {
			if ((boxW > 16) || (boxH > 16)) {
				Fail("字が大きすぎます", path);
			}
		}
		else if (sscanf(line, "ENCODING %d", &code) == 1) {
			if ((code >= 0) && (code < CODE_COUNT)) {
				bdf->exist[code] = 1;
				count++;
			}
		}
		else if (sscanf(line, "BBX %d %d %d %d", &w, &h, &x, &y) == 4) {
			;
		}
		else if (strncmp(line, "BITMAP", 6) == 0) {
			row = 0;
		}
	}
	fclose(fp);
	if (count == 0) {
		Fail("字がありません", path);
	}
}
//--------------------------------------------------------------------------------------------------
// Save
// Desc		: ファイルに書く
// Param	: 名前
//			: データ
//			: 大きさ
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void Save(const char *name, const unsigned char *data, size_t size)
{
	char path[PATH_MAX_SIZE];
	snprintf(path, sizeof(path), "%s/%s", gDestDir, name);
	FILE *fp = fopen(path, "wb");
	if (!fp || (fwrite(data, 1, size, fp) != size) || (fclose(fp) != 0)) {
		Fail("書けません", path);
	}
}
//--------------------------------------------------------------------------------------------------
// KanjiToJis
// Desc		: 並びの番号を、JIS コードにする
// Param	: 番号（シフトJIS の 8140H が 0）
// Return	: JIS コード
//--------------------------------------------------------------------------------------------------
static int KanjiToJis(int index)
{
	// シフトJIS の1バイト目は、JIS の2区ぶん（94 × 2 = 188字）
	int ku = index / 94;
	int ten = index % 94;
	return (((ku + 0x21) << 8) | (ten + 0x21));
}
//--------------------------------------------------------------------------------------------------
// MakeKanji
// Desc		: 漢字 16×16 と 12×12 を作る
// Param	: なし
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void MakeKanji(void)
{
	static unsigned char out16[KANJI_COUNT * 32];
	static unsigned char out12[KANJI_COUNT * 18];
	BDF bdf16, bdf12;

	LoadBdf(&bdf16, "shinonome/shnmk16.bdf");
	LoadBdf(&bdf12, "shinonome/shnmk12.bdf");
	for (int i = 0; i < KANJI_COUNT; i++) {
		int jis = KanjiToJis(i);
		unsigned char *p = &out16[i * 32];
		for (int y = 0; y < 16; y++) {
			*p++ = (unsigned char)(bdf16.rows[jis][y] >> 8);
			*p++ = (unsigned char)(bdf16.rows[jis][y]);
		}
		p = &out12[i * 18];
		for (int y = 0; y < 12; y += 2) {
			int a = bdf12.rows[jis][y] >> 4;
			int b = bdf12.rows[jis][y + 1] >> 4;
			*p++ = (unsigned char)(a >> 4);
			*p++ = (unsigned char)((a << 4) | (b >> 8));
			*p++ = (unsigned char)(b);
		}
	}
	Save("kanji16.bin", out16, sizeof(out16));
	Save("kanji12.bin", out12, sizeof(out12));
}
//--------------------------------------------------------------------------------------------------
// AnkToUnicode
// Desc		: ANK を、美咲フォントの全角の文字コードにする
// Param	: ANK
// Return	: Unicode。なければ 0
//--------------------------------------------------------------------------------------------------
static int AnkToUnicode(int ank)
{
	// A1H〜DFH。全角のカタカナ
	static const unsigned short KANA[63] = {
		0x3002, 0x300c, 0x300d, 0x3001, 0x30fb, 0x30f2, 0x30a1, 0x30a3, 0x30a5, 0x30a7, 0x30a9, 0x30e3, 0x30e5, 0x30e7, 0x30c3,
		0x30fc, 0x30a2, 0x30a4, 0x30a6, 0x30a8, 0x30aa, 0x30ab, 0x30ad, 0x30af, 0x30b1, 0x30b3, 0x30b5, 0x30b7, 0x30b9, 0x30bb, 0x30bd,
		0x30bf, 0x30c1, 0x30c4, 0x30c6, 0x30c8, 0x30ca, 0x30cb, 0x30cc, 0x30cd, 0x30ce, 0x30cf, 0x30d2, 0x30d5, 0x30d8, 0x30db, 0x30de,
		0x30df, 0x30e0, 0x30e1, 0x30e2, 0x30e4, 0x30e6, 0x30e8, 0x30e9, 0x30ea, 0x30eb, 0x30ec, 0x30ed, 0x30ef, 0x30f3, 0x309b, 0x309c
	};
	if (ank == 0x5c) {
		return (0xffe5);		// 円記号
	}
	if (ank == 0x7e) {
		return (0xffe3);		// 上線
	}
	if ((ank >= 0x21) && (ank <= 0x7d)) {
		return (0xff01 + (ank - 0x21));
	}
	if ((ank >= 0xa1) && (ank <= 0xdf)) {
		return (KANA[ank - 0xa1]);
	}
	return (0);
}
//--------------------------------------------------------------------------------------------------
// MakeAnk
// Desc		: ANK の4種類を作る
// Param	: なし
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void MakeAnk(void)
{
	static unsigned char out8x16[ANK_COUNT * 16];
	static unsigned char out6x12[ANK_COUNT * 12];
	static unsigned char out8x12[ANK_COUNT * 12];
	static unsigned char out8x8[ANK_COUNT * 8];
	BDF bdf16, bdf12, bdf8;

	LoadBdf(&bdf16, "shinonome/shnm8x16r.bdf");
	LoadBdf(&bdf12, "shinonome/shnm6x12r.bdf");
	LoadBdf(&bdf8, "misaki/misaki_gothic.bdf");
	for (int i = 0; i < ANK_COUNT; i++) {
		int unicode = AnkToUnicode(i);
		if ((unicode != 0) && !bdf8.exist[unicode]) {
			fprintf(stderr, "mkfont: 美咲フォントに U+%04X がありません\n", unicode);
		}
		for (int y = 0; y < 16; y++) {
			out8x16[i * 16 + y] = (unsigned char)(bdf16.rows[i][y] >> 8);
		}
		for (int y = 0; y < 12; y++) {

			// 8×12 は、6×12 を1ドットずらして重ねて太らせ、枠の真ん中に置く
			int bits = bdf12.rows[i][y] >> 8;
			out6x12[i * 12 + y] = (unsigned char)bits;
			out8x12[i * 12 + y] = (unsigned char)((bits | (bits >> 1)) >> 1);
		}
		for (int y = 0; y < 8; y++) {
			out8x8[i * 8 + y] = (unsigned char)((unicode != 0) ? (bdf8.rows[unicode][y] >> 8) : 0);
		}
	}
	Save("ank8x16.bin", out8x16, sizeof(out8x16));
	Save("ank6x12.bin", out6x12, sizeof(out6x12));
	Save("ank8x12.bin", out8x12, sizeof(out8x12));
	Save("ank8x8.bin", out8x8, sizeof(out8x8));
}
//--------------------------------------------------------------------------------------------------
// main
// Desc		: エントリーポイント
// Param	: 引数の数
//			: 引数
// Return	: 0=成功
//--------------------------------------------------------------------------------------------------
int main(int argc, char *argv[])
{
	if (argc != 3) {
		fprintf(stderr, "usage: mkfont fontdir outdir\n");
		return (1);
	}
	gSrcDir = argv[1];
	gDestDir = argv[2];
	MakeKanji();
	MakeAnk();
	return (0);
}
