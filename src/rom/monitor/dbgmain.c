//--------------------------------------------------------------------------------------------------
// File		: dbgmain.c
// Desc		: デバッガの ROM の、起動のあとの処理。待ち画面を出して、ホスト（huzdb、FXDB）を待つ
//
// 待ち画面は、HuC6271 の静止画（.rpic）。1度始めれば、ずっと表示される。
// プログラムが終わったときは、待ち画面に戻らず、プログラムの最後の画面のまま止まる（結果を見られるように）。
// BIOS の ROM では、代わりに menu.c を使う
//
// PSG は、リセットしても止まらない（HuC6230 の PSG のレジスタは、リセットされない）。音を鳴らしているプログラムを
// 止めて、リセットすると鳴り続けるので、起動のときに、全体の音量を 0 にする
// 【CAUTION】実機の ROM が、音を消していたかどうかは、分からない
//--------------------------------------------------------------------------------------------------
#include "io.h"
#include "monitor.h"
#include "pio.h"
#include "splash.h"
#include "video.h"

int gBootMode;				// 起動の引数（0: 入口 0 またはリセット、1: 入口 1）

//--------------------------------------------------------------------------------------------------
// romMain
// Desc		: 起動のあとの処理。前のプログラムの音を消して、待ち画面を出す。戻ると、startup.s が NMI を待つ
// Param	: 起動の引数
// Return	: なし
//--------------------------------------------------------------------------------------------------
void romMain(int mode)
{
	gBootMode = mode;
	PSG_MAIN_VOLUME = 0;
	pioInit();

	videoInit();
	videoKram(VIDEO_KRAM_RAINBOW, 0, (const unsigned short *)(&gSplash + 1), (gSplash.size + 1) / 2);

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
