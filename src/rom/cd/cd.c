//--------------------------------------------------------------------------------------------------
// File		: cd.c
// Desc		: CD-ROM ドライブの操作（曲の一覧、音楽の再生、データの読み込み）
//
// 出典: コマンドは SCSICMD.TXT と NXCD98.TXT。音量は C6230.WRI（PCM ボリューム）
//--------------------------------------------------------------------------------------------------
#include "cd.h"
#include "io.h"
#include "scsi.h"

#define	CD_CDB_SIZE			(12)

// コマンド
#define	CMD_TEST_UNIT_READY	(0x00)
#define	CMD_START_STOP		(0x1B)
#define	CMD_READ			(0x28)
#define	CMD_READ_SUBCHANNEL	(0x42)
#define	CMD_READ_TOC		(0x43)
#define	CMD_PLAY_TRACK		(0x48)
#define	CMD_PAUSE_RESUME	(0x4B)

#define	CD_MSF				(0x02)		// アドレスを、分・秒・フレームで受け取る
#define	CD_SUBQ				(0x40)
#define	CD_POSITION			(0x01)		// サブチャンネルの、現在位置の形式
#define	CD_CONTROL_DATA		(0x04)		// データのトラック
#define	CD_TRACK_LEADOUT	(0xAA)
#define	CD_AUDIO_PLAY		(0x11)		// サブチャンネルの、再生の状態
#define	CD_AUDIO_PAUSE		(0x12)

#define	CD_READ_BLOCKS		(16)		// 1回のコマンドで読むブロック数
#define	CD_READY_RETRY		(3)			// ディスクの交換などの知らせは、読むと消えるので、やり直す

// HuC6230
#define	PSG_MAIN_VOLUME		REG8(0x102)
#define	PCM_VOLUME_L		REG8(0x12A)
#define	PCM_VOLUME_R		REG8(0x12C)
#define	PCM_VOLUME_MAX		(0x3F)

static void ClearCdb(unsigned char *cdb, int command);
static long MsfToFrames(const unsigned char *msf);

//--------------------------------------------------------------------------------------------------
// ClearCdb
// Desc		: コマンドを、番号だけ入れて、残りを 0 にする
// Param	: コマンド（CD_CDB_SIZE バイト）
//			: 番号
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void ClearCdb(unsigned char *cdb, int command)
{
	int i;

	for (i = 0; i < CD_CDB_SIZE; i++) {
		cdb[i] = 0;
	}
	cdb[0] = (unsigned char)command;
}
//--------------------------------------------------------------------------------------------------
// MsfToFrames
// Desc		: 分・秒・フレームを、フレーム数にする
// Param	: 分、秒、フレームの3バイト
// Return	: フレーム数
//--------------------------------------------------------------------------------------------------
static long MsfToFrames(const unsigned char *msf)
{
	return ((((long)msf[0] * 60) + msf[1]) * CD_FRAMES + msf[2]);
}
//--------------------------------------------------------------------------------------------------
// cdInit
// Desc		: ドライブを使えるようにして、CD の音量を最大にする。PSG は消す
// Param	: なし
// Return	: なし
//--------------------------------------------------------------------------------------------------
void cdInit(void)
{
	scsiInit();
	PSG_MAIN_VOLUME = 0;
	PCM_VOLUME_L = PCM_VOLUME_MAX;
	PCM_VOLUME_R = PCM_VOLUME_MAX;
}
//--------------------------------------------------------------------------------------------------
// cdExit
// Desc		: 音を止めて、CD の音量を 0 にする
// Param	: なし
// Return	: なし
//--------------------------------------------------------------------------------------------------
void cdExit(void)
{
	cdStop();
	PCM_VOLUME_L = 0;
	PCM_VOLUME_R = 0;
}
//--------------------------------------------------------------------------------------------------
// cdIsReady
// Desc		: ディスクが入っていて、読めるか
// Param	: なし
// Return	: CD_NOT_READY、CD_READY、CD_READY_CHANGED
//--------------------------------------------------------------------------------------------------
int cdIsReady(void)
{
	unsigned char cdb[CD_CDB_SIZE];
	int status;
	int i;

	for (i = 0; i < CD_READY_RETRY; i++) {
		ClearCdb(cdb, CMD_TEST_UNIT_READY);
		status = scsiCommand(CD_ID, cdb, 0, 0);
		if (status == SCSI_GOOD) {
			return ((i == 0) ? CD_READY : CD_READY_CHANGED);
		}
		if (status == SCSI_ERROR) {		// ドライブがない
			break;
		}
	}
	return (CD_NOT_READY);
}
//--------------------------------------------------------------------------------------------------
// cdReadToc
// Desc		: 曲の一覧を読む
// Param	: 出力先
// Return	: 0=成功
//--------------------------------------------------------------------------------------------------
int cdReadToc(CDTOC *toc)
{
	// 1曲ずつ読む。まとめて読むより遅いが、大きな作業領域がいらない

	unsigned char cdb[CD_CDB_SIZE];
	unsigned char data[4 + 8];
	int track;

	toc->first = 1;
	toc->last = 0;
	for (track = 1; ; track++) {
		ClearCdb(cdb, CMD_READ_TOC);
		cdb[1] = CD_MSF;
		cdb[6] = (unsigned char)((track > toc->last) && (track > 1) ? CD_TRACK_LEADOUT : track);
		cdb[8] = sizeof(data);
		if (scsiCommand(CD_ID, cdb, data, sizeof(data)) != SCSI_GOOD) {
			return (-1);
		}
		if (track == 1) {
			toc->first = data[2];
			toc->last = data[3];
			if ((toc->first < 1) || (toc->last > CD_TRACK_MAX) || (toc->first > toc->last)) {
				return (-1);
			}

			// 1曲目が1番とは限らない
			track = toc->first;
		}
		toc->start[track] = MsfToFrames(&data[4 + 5]);
		toc->isAudio[track] = (char)((track <= toc->last) && ((data[4 + 1] & CD_CONTROL_DATA) == 0));
		if (track > toc->last) {
			return (0);
		}
	}
}
//--------------------------------------------------------------------------------------------------
// cdRead
// Desc		: データを読む
// Param	: 先頭の論理ブロック
//			: ブロック数
//			: 読み込み先
// Return	: 0=成功
//--------------------------------------------------------------------------------------------------
int cdRead(long block, long blocks, unsigned char *data)
{
	unsigned char cdb[CD_CDB_SIZE];
	long count;

	while (blocks > 0) {
		count = (blocks > CD_READ_BLOCKS) ? CD_READ_BLOCKS : blocks;
		ClearCdb(cdb, CMD_READ);
		cdb[2] = (unsigned char)(block >> 24);
		cdb[3] = (unsigned char)(block >> 16);
		cdb[4] = (unsigned char)(block >> 8);
		cdb[5] = (unsigned char)block;
		cdb[8] = (unsigned char)count;
		if (scsiCommand(CD_ID, cdb, data, count * CD_BLOCK_SIZE) != SCSI_GOOD) {
			return (-1);
		}
		block += count;
		blocks -= count;
		data += count * CD_BLOCK_SIZE;
	}
	return (0);
}
//--------------------------------------------------------------------------------------------------
// cdPlay
// Desc		: 音楽を再生する。続いた曲は、切れ目なく続く
// Param	: 最初の曲
//			: 最後の曲
// Return	: 0=成功
//--------------------------------------------------------------------------------------------------
int cdPlay(int first, int last)
{
	unsigned char cdb[CD_CDB_SIZE];

	// 終わりは、次の曲の頭の手前まで。ディスクの最後より大きい番号は、ディスクの終わりになる
	ClearCdb(cdb, CMD_PLAY_TRACK);
	cdb[4] = (unsigned char)first;
	cdb[5] = 1;
	cdb[7] = (unsigned char)(last + 1);
	cdb[8] = 1;
	return ((scsiCommand(CD_ID, cdb, 0, 0) == SCSI_GOOD) ? 0 : -1);
}
//--------------------------------------------------------------------------------------------------
// cdPause
// Desc		: 一時停止する、または再開する
// Param	: 0 以外なら一時停止、0 なら再開
// Return	: 0=成功
//--------------------------------------------------------------------------------------------------
int cdPause(int isPause)
{
	unsigned char cdb[CD_CDB_SIZE];

	ClearCdb(cdb, CMD_PAUSE_RESUME);
	cdb[8] = (unsigned char)(isPause ? 0 : 1);
	return ((scsiCommand(CD_ID, cdb, 0, 0) == SCSI_GOOD) ? 0 : -1);
}
//--------------------------------------------------------------------------------------------------
// cdStop
// Desc		: 再生を止める
// Param	: なし
// Return	: 0=成功
//--------------------------------------------------------------------------------------------------
int cdStop(void)
{
	unsigned char cdb[CD_CDB_SIZE];

	ClearCdb(cdb, CMD_START_STOP);
	return ((scsiCommand(CD_ID, cdb, 0, 0) == SCSI_GOOD) ? 0 : -1);
}
//--------------------------------------------------------------------------------------------------
// cdStatus
// Desc		: 再生の状態を調べる
// Param	: 出力先
// Return	: 0=成功
//--------------------------------------------------------------------------------------------------
int cdStatus(CDSTATUS *status)
{
	unsigned char cdb[CD_CDB_SIZE];
	unsigned char data[16];

	ClearCdb(cdb, CMD_READ_SUBCHANNEL);
	cdb[1] = CD_MSF;
	cdb[2] = CD_SUBQ;
	cdb[3] = CD_POSITION;
	cdb[8] = sizeof(data);
	if (scsiCommand(CD_ID, cdb, data, sizeof(data)) != SCSI_GOOD) {
		return (-1);
	}
	status->state = (data[1] == CD_AUDIO_PLAY) ? CD_PLAY : ((data[1] == CD_AUDIO_PAUSE) ? CD_PAUSE : CD_STOP);
	status->track = data[6];
	status->frames = (data[7] == 0) ? 0 : MsfToFrames(&data[13]);
	return (0);
}
