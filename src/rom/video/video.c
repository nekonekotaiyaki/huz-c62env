//--------------------------------------------------------------------------------------------------
// File		: video.c
// Desc		: ROM の画面。HuC6261、HuC6270、HuC6271、HuC6272 のレジスタを、直接操作する
//
// 面の重なりは、手前から、スプライト、HuC6270 の BG、HuC6272 の BG0（256色、内部ドット）。
// BG は、いつもセロファンをかける。黒い所は後ろの絵が暗く見え、白い字はそのまま出る（半透明の帯）
//
// 出典: HuC6261 は C6261.WRI。HuC6270 の値は、同じ資料の 2.9 の標準値。HuC6271 は C6271.pdf。HuC6272 のレジスタの番号は DEV72.H
//--------------------------------------------------------------------------------------------------
#include "video.h"
#include "io.h"

#define	VCE_AR				REG16(0x300)
#define	VCE_DR				REG16(0x304)
#define	RAINBOW_CR			REG8(0x204)						// HuC6271 の R01
#define	SUP_AR(ch)			REG16(0x400 + ((ch) << 8))		// 読むと SR
#define	SUP_DR(ch)			REG16(0x404 + ((ch) << 8))

// HuC6261
#define	VCE_CR				(0x00)
#define	VCE_CPA				(0x01)
#define	VCE_CPW				(0x02)
#define	VCE_CPO1			(0x04)
#define	VCE_CPO2			(0x05)
#define	VCE_CPO3			(0x06)
#define	VCE_CPO4			(0x07)
#define	VCE_PRI1			(0x08)
#define	VCE_PRI2			(0x09)
#define	VCE_CCR				(0x0D)
#define	VCE_BLE				(0x0E)
#define	VCE_SPBL			(0x0F)
#define	VCE_BL1A			(0x10)
#define	VCE_BL1B			(0x11)

// HuC6270
#define	SUP_MAWR			(0x00)
#define	SUP_VWR				(0x02)
#define	SUP_CR				(0x05)
#define	SUP_RCR				(0x06)
#define	SUP_BXR				(0x07)
#define	SUP_BYR				(0x08)
#define	SUP_MWR				(0x09)
#define	SUP_HSR				(0x0A)
#define	SUP_HDR				(0x0B)
#define	SUP_VPR				(0x0C)
#define	SUP_VDW				(0x0D)
#define	SUP_VCR				(0x0E)
#define	SUP_DCR				(0x0F)
#define	SUP_DVSSR			(0x13)
#define	SUP_CR_DISPLAY		(0x00C0)	// BG とスプライトを表示
#define	SUP_SR_VD			(0x0020)	// 垂直帰線期間に入った

// HuC6272
#define	KING_KRAM_AWR		(0x0D)
#define	KING_KRAM_DATA		(0x0E)
#define	KING_KRAM_PAGE		(0x0F)
#define	KING_BG_MODE		(0x10)
#define	KING_BG_PRI			(0x12)
#define	KING_BG_MPAR		(0x13)
#define	KING_BG_MPDR		(0x14)
#define	KING_BG_MPCR		(0x15)
#define	KING_BG_SSCR		(0x16)
#define	KING_BG_BAT0		(0x20)
#define	KING_BG_CG0			(0x21)
#define	KING_BG_SBAT0		(0x22)
#define	KING_BG_SCG0		(0x23)
#define	KING_BG_SIZE0		(0x2C)
#define	KING_BG_BSX0		(0x30)
#define	KING_BG_BSY0		(0x31)
#define	KING_KR_CR			(0x40)
#define	KING_KR_TSA			(0x41)
#define	KING_KR_TSR			(0x42)
#define	KING_KR_LEN			(0x43)
#define	KING_KS_MODE		(0x50)
#define	KING_KRAM_MODE		(0x61)

#define	KING_AWR_INC		(0x0004)	// 1ワード書くごとに、アドレスを1進める（上位16ビットの値）
#define	KING_AWR_PAGE1		(0x8000)	// ページ1（上位16ビットの値）
#define	KING_PAGE_RAINBOW	(0x1000)	// HuC6271 への転送は、ページ1から
#define	KING_KR_ON			(0x0001)
#define	KING_KR_TOP			(8)			// 画面の一番上から表示する、転送開始のラスター
#define	KING_MODE_INNER256	(0x0003)	// 内部ドット 256色
#define	KING_MP_NOP			(0x0100)	// マイクロプログラム: 何もしない
#define	KING_MP_COUNT		(16)

// HuC6271
#define	RAINBOW_CR_RESET	(0x00)
#define	RAINBOW_CR_RUN		(0x01)

static void SetVce(int no, int data);
static void SetSup(int ch, int no, int data);
static void SetKing(int no, int data);
static void InitVce(void);
static void InitSup(void);
static void InitKing(void);

//--------------------------------------------------------------------------------------------------
// SetVce
// Desc		: HuC6261 のレジスタに書く
// Param	: 番号
//			: 値
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void SetVce(int no, int data)
{
	VCE_AR = no;
	VCE_DR = data;
}
//--------------------------------------------------------------------------------------------------
// SetSup
// Desc		: HuC6270 のレジスタに書く
// Param	: 0=上位（#0）、1=下位（#1）
//			: 番号
//			: 値
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void SetSup(int ch, int no, int data)
{
	SUP_AR(ch) = no;
	SUP_DR(ch) = data;
}
//--------------------------------------------------------------------------------------------------
// SetKing
// Desc		: HuC6272 のレジスタ（16ビット）に書く
// Param	: 番号
//			: 値
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void SetKing(int no, int data)
{
	KING_AR = no;
	KING_DRL = data;
}
//--------------------------------------------------------------------------------------------------
// InitVce
// Desc		: HuC6261 を決める。表示はしない
// Param	: なし
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void InitVce(void)
{
	SetVce(VCE_CR, 0x0000);					// 263ライン、5MHz、16色、全部の面を消す
	SetVce(VCE_CPO1, ((VIDEO_PAL_SPRITE >> 1) << 8) | (VIDEO_PAL_BG >> 1));
	SetVce(VCE_CPO2, VIDEO_PAL_KING >> 1);
	SetVce(VCE_CPO3, 0x0000);
	SetVce(VCE_CPO4, 0x0000);
	SetVce(VCE_PRI1, 0x0076);				// スプライト 7、BG 6、HuC6271 0
	SetVce(VCE_PRI2, 0x4321);				// BMG0 1

	// BG に、セロファンの1番。後ろの絵を 3/8 にして、BG を足す
	SetVce(VCE_CCR, 0x0088);
	SetVce(VCE_BLE, 0x0001);
	SetVce(VCE_SPBL, 0x0000);
	SetVce(VCE_BL1A, 0x0888);
	SetVce(VCE_BL1B, 0x0333);
}
//--------------------------------------------------------------------------------------------------
// InitSup
// Desc		: HuC6270 を2つとも決める。下位は使わないので、表示しない
// Param	: なし
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void InitSup(void)
{
	int ch;

	for (ch = 0; ch < 2; ch++) {
		SetSup(ch, SUP_CR, 0x0000);
		SetSup(ch, SUP_RCR, 0x0000);
		SetSup(ch, SUP_BXR, 0x0000);
		SetSup(ch, SUP_BYR, 0x0000);
		SetSup(ch, SUP_MWR, 0x0000);		// 32 × 32
		SetSup(ch, SUP_HSR, 0x0202);
		SetSup(ch, SUP_HDR, 0x041F);
		SetSup(ch, SUP_VPR, 0x1102);
		SetSup(ch, SUP_VDW, 0x00EF);
		SetSup(ch, SUP_VCR, 0x0002);
		SetSup(ch, SUP_DCR, 0x0000);
	}
	videoVramFill(VIDEO_VRAM_TILE, 0, 16);	// 字のない所のタイル（透明）
	videoVramFill(VIDEO_VRAM_BAT, VIDEO_VRAM_TILE >> 4, VIDEO_BAT_W * VIDEO_BAT_H);
	videoVramFill(VIDEO_VRAM_SAT, 0, VIDEO_SPRITE_MAX * 4);
	SetSup(0, SUP_DVSSR, VIDEO_VRAM_SAT);
	SetSup(0, SUP_CR, SUP_CR_DISPLAY);
}
//--------------------------------------------------------------------------------------------------
// InitKing
// Desc		: HuC6272 を決める。BG0 を、内部ドット 256色、256 × 256 にする
// Param	: なし
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void InitKing(void)
{
	int i;

	SetKing(KING_KRAM_MODE, 0x0001);
	SetKing(KING_KRAM_PAGE, 0x0000);
	SetKing(KING_KR_CR, 0x0000);
	SetKing(KING_KS_MODE, 0x0000);

	// マイクロプログラム。1ブロック（8ドット）で、BG0 の CG を4ワード読む
	SetKing(KING_BG_MPCR, 0x0000);
	SetKing(KING_BG_MPAR, 0x0000);
	for (i = 0; i < KING_MP_COUNT; i++) {
		SetKing(KING_BG_MPDR, (i < 4) ? i : KING_MP_NOP);
	}
	SetKing(KING_BG_MPCR, 0x0001);

	SetKing(KING_BG_MODE, KING_MODE_INNER256);
	SetKing(KING_BG_PRI, 0x0001);			// BG0 だけ
	SetKing(KING_BG_SSCR, 0x0001);
	SetKing(KING_BG_BAT0, 0x0000);
	SetKing(KING_BG_CG0, 0x0000);
	SetKing(KING_BG_SBAT0, 0x0000);
	SetKing(KING_BG_SCG0, 0x0000);
	SetKing(KING_BG_SIZE0, 0x8888);
	SetKing(KING_BG_BSX0, 0x0000);
	SetKing(KING_BG_BSY0, 0x0000);
}
//--------------------------------------------------------------------------------------------------
// videoInit
// Desc		: 画面を使えるようにする。何も表示しない状態になる
// Param	: なし
// Return	: なし
//--------------------------------------------------------------------------------------------------
void videoInit(void)
{
	InitVce();
	InitSup();
	InitKing();
	RAINBOW_CR = RAINBOW_CR_RESET;
}
//--------------------------------------------------------------------------------------------------
// videoExit
// Desc		: 何も表示しない状態にする。ほかのプログラムを始める前に呼ぶ
// Param	: なし
// Return	: なし
//--------------------------------------------------------------------------------------------------
void videoExit(void)
{
	SetVce(VCE_CR, 0x0000);
	SetVce(VCE_BLE, 0x0000);
	SetSup(0, SUP_CR, 0x0000);
	SetSup(1, SUP_CR, 0x0000);
	SetKing(KING_BG_MODE, 0x0000);
	SetKing(KING_BG_PRI, 0x0000);
}
//--------------------------------------------------------------------------------------------------
// videoSetDisplay
// Desc		: 表示する面を決める
// Param	: 面（VIDEO_BG など。足し合わせる）
// Return	: なし
//--------------------------------------------------------------------------------------------------
void videoSetDisplay(int planes)
{
	SetVce(VCE_CR, planes);
}
//--------------------------------------------------------------------------------------------------
// videoWaitVblank
// Desc		: 次の垂直帰線期間まで待つ。スプライトの表は、このあと HuC6270 に送られる
// Param	: なし
// Return	: なし
//--------------------------------------------------------------------------------------------------
void videoWaitVblank(void)
{
	// 割り込みは使わない。フラグは、SR を読むと消える

	(void)SUP_AR(0);
	while ((SUP_AR(0) & SUP_SR_VD) == 0) {
	}
	SetSup(0, SUP_DVSSR, VIDEO_VRAM_SAT);
}
//--------------------------------------------------------------------------------------------------
// videoPalette
// Desc		: パレットに書く
// Param	: 先頭（0〜511）
//			: 色（Y8 U4 V4）
//			: 数
// Return	: なし
//--------------------------------------------------------------------------------------------------
void videoPalette(int start, const unsigned short *colors, int count)
{
	SetVce(VCE_CPA, start);
	VCE_AR = VCE_CPW;
	while (count > 0) {
		VCE_DR = *colors;
		colors++;
		count--;
	}
}
//--------------------------------------------------------------------------------------------------
// videoKram
// Desc		: KRAM に書く。BG0 の絵は、ページの先頭から、横256ドット、1ワードに2ドット
// Param	: ページ（VIDEO_KRAM_KING など）
//			: ページの中のアドレス（ワード）
//			: データ
//			: ワード数。128K まで
// Return	: なし
//--------------------------------------------------------------------------------------------------
void videoKram(int page, int address, const unsigned short *data, int words)
{
	KING_AR = KING_KRAM_AWR;
	KING_DRL = address;
	KING_DRH = KING_AWR_INC | ((page != 0) ? KING_AWR_PAGE1 : 0) | (address >> 16);
	KING_AR = KING_KRAM_DATA;
	while (words > 0) {
		KING_DRL = *data;
		data++;
		words--;
	}
}
//--------------------------------------------------------------------------------------------------
// videoRainbowStart
// Desc		: HuC6271 への転送を始める。画面の一番上から表示する。先に videoRainbowFrame() で、コマを決めておくこと
// Param	: 16ラスターのブロックの数（1〜15）
// Return	: なし
//--------------------------------------------------------------------------------------------------
void videoRainbowStart(int blocks)
{
	RAINBOW_CR = RAINBOW_CR_RUN;
	SetKing(KING_KRAM_PAGE, KING_PAGE_RAINBOW);
	SetKing(KING_KR_TSR, KING_KR_TOP);
	SetKing(KING_KR_LEN, blocks);
	SetKing(KING_KR_CR, KING_KR_ON);
}
//--------------------------------------------------------------------------------------------------
// videoRainbowFrame
// Desc		: HuC6271 に送るコマを決める。垂直帰線期間に呼べば、次のフレームから表示される
// Param	: KRAM のページ1のアドレス（ワード）
// Return	: なし
//--------------------------------------------------------------------------------------------------
void videoRainbowFrame(int address)
{
	KING_AR = KING_KR_TSA;
	KING_DR = address;
}
//--------------------------------------------------------------------------------------------------
// videoRainbowStop
// Desc		: HuC6271 への転送をやめる
// Param	: なし
// Return	: なし
//--------------------------------------------------------------------------------------------------
void videoRainbowStop(void)
{
	SetKing(KING_KR_CR, 0x0000);
	SetKing(KING_KRAM_PAGE, 0x0000);
	RAINBOW_CR = RAINBOW_CR_RESET;
}
//--------------------------------------------------------------------------------------------------
// videoVram
// Desc		: HuC6270（上位）の VRAM に書く
// Param	: アドレス（ワード）
//			: データ
//			: ワード数
// Return	: なし
//--------------------------------------------------------------------------------------------------
void videoVram(int address, const unsigned short *data, int words)
{
	SetSup(0, SUP_MAWR, address);
	SUP_AR(0) = SUP_VWR;
	while (words > 0) {
		SUP_DR(0) = *data;
		data++;
		words--;
	}
}
//--------------------------------------------------------------------------------------------------
// videoVramFill
// Desc		: HuC6270（上位）の VRAM を、同じ値で埋める
// Param	: アドレス（ワード）
//			: 値
//			: ワード数
// Return	: なし
//--------------------------------------------------------------------------------------------------
void videoVramFill(int address, int data, int words)
{
	SetSup(0, SUP_MAWR, address);
	SUP_AR(0) = SUP_VWR;
	while (words > 0) {
		SUP_DR(0) = data;
		words--;
	}
}
//--------------------------------------------------------------------------------------------------
// videoSprite
// Desc		: スプライトの表に書く。次の videoWaitVblank() のあとに表示される
// Param	: 番号（0〜63。小さいほど手前）
//			: X（画面の左端が 0）
//			: Y（画面の上端が 0）
//			: 絵の番号（16 × 16 ドットの単位。VIDEO_VRAM_SPRITE が 0）
//			: 属性（VIDEO_SPR_*。下位4ビットは、パレットの番号）
// Return	: なし
//--------------------------------------------------------------------------------------------------
void videoSprite(int no, int x, int y, int pattern, int attr)
{
	SetSup(0, SUP_MAWR, VIDEO_VRAM_SAT + (no * 4));
	SUP_AR(0) = SUP_VWR;
	SUP_DR(0) = y + 64;
	SUP_DR(0) = x + 32;
	SUP_DR(0) = (VIDEO_VRAM_SPRITE >> 5) + (pattern * 2);
	SUP_DR(0) = attr;
}
