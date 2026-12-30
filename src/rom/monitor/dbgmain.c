//--------------------------------------------------------------------------------------------------
// File		: dbgmain.c
// Desc		: デバッガの ROM の、起動のあとの処理。待ち画面を出して、ホスト（huzdb、FXDB）を待つ
//
// 待ち画面は、HuC6271 の静止画（.rpic）。1度始めれば、ずっと表示される。
// プログラムが終わったときは、待ち画面に戻らず、プログラムの最後の画面のまま止まる（結果を見られるように）。
// BIOS の ROM では、代わりに menu.c を使う
//--------------------------------------------------------------------------------------------------
#include "monitor.h"
#include "pio.h"
#include "video.h"

// .rpic の形（huz-c62tool の imageconv が作る）。ヘッダーのあとに、データが続く
typedef struct {
	unsigned char	type;
	unsigned char	bpp;
	unsigned short	size;			// データの大きさ（バイト）
	unsigned short	width;
	unsigned short	height;
	unsigned char	blocks;			// 16ラスターのブロックの数
	unsigned char	reserved[7];
} RPICHEADER;

extern const RPICHEADER gSplash;

int gBootMode;				// 起動の引数（0: 入口 0 またはリセット、1: 入口 1）

//--------------------------------------------------------------------------------------------------
// romMain
// Desc		: 起動のあとの処理。戻ると、startup.s が NMI を待つ
// Param	: 起動の引数
// Return	: なし
//--------------------------------------------------------------------------------------------------
void romMain(int mode)
{
	gBootMode = mode;
	pioInit();

	videoInit();
	videoKram(VIDEO_KRAM_RAINBOW, (const unsigned short *)(&gSplash + 1), (gSplash.size + 1) / 2);

	// 画面を切り替える前に、送り始めておく
	videoWaitVblank();
	videoRainbowFrame(0);
	videoRainbowStart(gSplash.blocks);
	videoWaitVblank();
	videoWaitVblank();
	videoSetDisplay(VIDEO_RAINBOW);
}
//--------------------------------------------------------------------------------------------------
// romLeave
// Desc		: ホストが、主メモリのプログラムを始める。待ち画面を消す
// Param	: なし
// Return	: なし
//--------------------------------------------------------------------------------------------------
void romLeave(void)
{
	videoRainbowStop();
	videoExit();
}
