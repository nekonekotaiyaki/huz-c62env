//--------------------------------------------------------------------------------------------------
// File		: video.h
// Desc		: ROM の画面。HuC6261、HuC6270、HuC6271、HuC6272 のレジスタを、直接操作する
//
// レジスタは、I/O 空間のイメージ（0x80000000〜）を通して、主メモリと同じ命令で読み書きする
//--------------------------------------------------------------------------------------------------
#ifndef	__ROM_VIDEO_H__
#define	__ROM_VIDEO_H__

// 画面の大きさ
#define	VIDEO_W				(256)
#define	VIDEO_H				(240)

// 面。videoSetDisplay() に渡す
#define	VIDEO_BG			(0x0100)	// HuC6270 の BG
#define	VIDEO_SPRITE		(0x0200)	// HuC6270 のスプライト
#define	VIDEO_KING0			(0x0400)	// HuC6272 の BG0
#define	VIDEO_RAINBOW		(0x4000)	// HuC6271 の動画

// パレットの使い分け（0〜511）
#define	VIDEO_PAL_KING		(0x000)		// HuC6272。256色
#define	VIDEO_PAL_SPRITE	(0x100)		// スプライト
#define	VIDEO_PAL_BG		(0x180)		// HuC6270 の BG

// HuC6270 の VRAM の使い分け（ワード）
#define	VIDEO_VRAM_BAT		(0x0000)	// 32 × 32
#define	VIDEO_VRAM_SAT		(0x0800)	// 64 個
#define	VIDEO_VRAM_TILE		(0x1000)	// BG の字
#define	VIDEO_VRAM_SPRITE	(0x4000)	// スプライトの絵
#define	VIDEO_BAT_W			(32)
#define	VIDEO_BAT_H			(32)
#define	VIDEO_SPRITE_MAX	(64)

// KRAM の使い分け。videoKram() に渡す
#define	VIDEO_KRAM_KING		(0)			// ページ0。HuC6272 の BG0 の絵
#define	VIDEO_KRAM_RAINBOW	(1)			// ページ1。HuC6271 の動画

// スプライトの属性。videoSprite() に渡す（SATB の4ワード目と同じ）
#define	VIDEO_SPR_FRONT		(0x0080)	// BG より手前
#define	VIDEO_SPR_W32		(0x0100)	// 横32ドット
#define	VIDEO_SPR_H32		(0x1000)	// 縦32ドット

void videoInit(void);
void videoExit(void);
void videoSetDisplay(int planes);
void videoWaitVblank(void);
void videoPalette(int start, const unsigned short *colors, int count);
void videoKram(int page, int address, const unsigned short *data, int words);
void videoRainbowStart(int blocks);
void videoRainbowFrame(int address);
void videoRainbowStop(void);
void videoVram(int address, const unsigned short *data, int words);
void videoVramFill(int address, int data, int words);
void videoSprite(int no, int x, int y, int pattern, int attr);

#endif	// __ROM_VIDEO_H__
