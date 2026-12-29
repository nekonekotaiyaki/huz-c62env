//--------------------------------------------------------------------------------------------------
// File		: disc.h
// Desc		: CD から起動するプログラムを調べて、読み込む
//--------------------------------------------------------------------------------------------------
#ifndef	__ROM_DISC_H__
#define	__ROM_DISC_H__

#define	DISC_TITLE_SIZE		(32)

// 起動できるディスクの情報
typedef struct {
	char			title[DISC_TITLE_SIZE + 1];	// タイトル（シフトJIS）
	int				track;			// データのトラックの番号
	long			block;			// プログラムの位置（論理ブロック）
	long			blocks;			// 長さ（ブロック）
	unsigned long	address;		// 読み込み先
	unsigned long	entry;			// 実行を始めるアドレス
} DISCINFO;

int discReadInfo(DISCINFO *info);
int discLoad(const DISCINFO *info);
void discRun(const DISCINFO *info);

#endif	// __ROM_DISC_H__
