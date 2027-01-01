//--------------------------------------------------------------------------------------------------
// File		: splash.h
// Desc		: タイトルの入った絵。HuC6271 の静止画（.rpic）。デバッガの ROM の待ち画面と、CD から起動するときの、ロゴのあとに使う
//--------------------------------------------------------------------------------------------------
#ifndef	__ROM_SPLASH_H__
#define	__ROM_SPLASH_H__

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

#endif	// __ROM_SPLASH_H__
