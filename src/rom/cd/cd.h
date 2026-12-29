//--------------------------------------------------------------------------------------------------
// File		: cd.h
// Desc		: CD-ROM ドライブの操作（曲の一覧、音楽の再生、データの読み込み）
//--------------------------------------------------------------------------------------------------
#ifndef	__ROM_CD_H__
#define	__ROM_CD_H__

#define	CD_TRACK_MAX		(99)
#define	CD_FRAMES			(75)		// 1秒のフレーム数
#define	CD_ID				(2)			// ドライブの SCSI ID
#define	CD_BLOCK_SIZE		(2048)		// データの1ブロックの大きさ
#define	CD_BLOCK_MAX		(450000L)	// ブロックの番号の上限（100分）
#define	CD_PREGAP			(150)		// 論理ブロック 0 の、フレームの番号

// cdIsReady の結果
#define	CD_NOT_READY		(0)
#define	CD_READY			(1)
#define	CD_READY_CHANGED	(2)			// 読めるが、その前に知らせがあった（ディスクの交換など）

// 曲の一覧
typedef struct {
	int		first;							// 最初の曲の番号
	int		last;							// 最後の曲の番号
	long	start[CD_TRACK_MAX + 2];		// [番号] 曲の始まり（フレーム）。[last + 1] は、ディスクの終わり
	char	isAudio[CD_TRACK_MAX + 2];		// [番号] 0 以外なら、音楽の曲
} CDTOC;

// 再生の状態
#define	CD_PLAY				(0)
#define	CD_PAUSE			(1)
#define	CD_STOP				(2)
typedef struct {
	int		state;			// CD_PLAY など
	int		track;			// 曲の番号
	long	frames;			// 曲の始まりからのフレーム数。曲の前の空きでは 0
} CDSTATUS;

void cdInit(void);
void cdExit(void);
int cdIsReady(void);
int cdReadToc(CDTOC *toc);
int cdRead(long block, long blocks, unsigned char *data);
int cdPlay(int first, int last);
int cdPause(int isPause);
int cdStop(void);
int cdStatus(CDSTATUS *status);

#endif	// __ROM_CD_H__
