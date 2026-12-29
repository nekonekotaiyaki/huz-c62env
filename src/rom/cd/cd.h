//--------------------------------------------------------------------------------------------------
// File		: cd.h
// Desc		: CD-ROM ドライブの操作（曲の一覧、音楽の再生）
//--------------------------------------------------------------------------------------------------
#ifndef	__ROM_CD_H__
#define	__ROM_CD_H__

#define	CD_TRACK_MAX		(99)
#define	CD_FRAMES			(75)		// 1秒のフレーム数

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
int cdIsReady(void);
int cdReadToc(CDTOC *toc);
int cdPlay(int first, int last);
int cdPause(int isPause);
int cdStop(void);
int cdStatus(CDSTATUS *status);

#endif	// __ROM_CD_H__
