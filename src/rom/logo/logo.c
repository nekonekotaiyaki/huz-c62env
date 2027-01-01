//--------------------------------------------------------------------------------------------------
// File		: logo.c
// Desc		: 起動のロゴ。HuC6271 の動画（.rmpv）を、全部 KRAM に置いて、1回だけ再生する。そのあと、タイトルの絵をしばらく出す
//
// 1コマ目は、メニューの背景と同じ絵なので、メニューの夜空から、そのまま汽車が走り出すように見える
//--------------------------------------------------------------------------------------------------
#include "logo.h"
#include "splash.h"
#include "video.h"

#define	VSYNC_RATE			(60)
#define	SPLASH_TIME			(120)		// タイトルの絵を出す長さ（1/60 秒単位）

// .rmpv の形（huz-c62tool の movieconv が作る）。ヘッダーのあとに、コマの表と、データが続く
typedef struct {
	unsigned char	type;
	unsigned char	bpp;
	unsigned short	size;
	unsigned short	width;
	unsigned short	height;
	unsigned char	blocks;			// 16ラスターのブロックの数
	unsigned char	frameRate;
	unsigned short	frameCount;
	unsigned long	dataSize;
} RMPVHEADER;
typedef struct {
	unsigned long	offset;			// ファイルの先頭からの位置（バイト）
	unsigned long	size;
} RMPVFRAME;

extern const RMPVHEADER gLogo;

//--------------------------------------------------------------------------------------------------
// logoPlay
// Desc		: ロゴを再生して、タイトルの絵を出す。終わると、何も表示しない状態で戻る
// Param	: なし
// Return	: なし
//--------------------------------------------------------------------------------------------------
void logoPlay(void)
{
	// 同じ絵のコマは、同じデータを指している

	const RMPVFRAME *frames;
	const unsigned char *data;
	int interval;
	int splash;
	int i;
	int j;

	frames = (const RMPVFRAME *)(&gLogo + 1);
	data = (const unsigned char *)(frames + gLogo.frameCount);
	videoKram(VIDEO_KRAM_RAINBOW, 0, (const unsigned short *)data, (int)(gLogo.dataSize / 2));

	// タイトルの絵は、動画のすぐ後ろに置く。動画の最後のコマから、間をあけずに切り替えられる
	splash = (int)((gLogo.dataSize + 1) / 2);
	videoKram(VIDEO_KRAM_RAINBOW, splash, (const unsigned short *)(&gSplash + 1), (gSplash.size + 1) / 2);

	// 画面を切り替える前に、1コマ目を送り始めておく
	videoWaitVblank();
	videoRainbowFrame(0);
	videoRainbowStart(gLogo.blocks);
	videoWaitVblank();
	videoWaitVblank();
	videoSetDisplay(VIDEO_RAINBOW);

	interval = VSYNC_RATE / gLogo.frameRate;
	for (i = 0; i < gLogo.frameCount; i++) {
		videoRainbowFrame((int)((frames[i].offset - frames[0].offset) / 2));
		for (j = 0; j < interval; j++) {
			videoWaitVblank();
		}
	}
	videoRainbowFrame(splash);
	for (i = 0; i < SPLASH_TIME; i++) {
		videoWaitVblank();
	}
	videoSetDisplay(0);
	videoRainbowStop();
}
